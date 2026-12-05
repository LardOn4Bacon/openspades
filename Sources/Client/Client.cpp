/*
 Copyright (c) 2013 yvt
 based on code of pysnip (c) Mathias Kaerlev 2011-2012.

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include <enet/enet.h>

#include "Client.h"
#include <Draw/GLRenderer.h>
#include <Gui/ConsoleChrome.h>
#include "Fonts.h"
#include <Core/FileManager.h>
#include <Core/IStream.h>
#include <Core/PhaseTimer.h>
#include <Core/Settings.h>
#include <Core/Strings.h>

#include "IAudioChunk.h"
#include "IAudioDevice.h"

#include "CenterMessageView.h"
#include "ChatWindow.h"
#include "ClientPlayer.h"
#include "ClientUI.h"
#include "CTFGameMode.h"
#include "GameMap.h"
#include "GameProperties.h"
#include "HurtRingView.h"
#include "LimboView.h"
#include "MapView.h"
#include "PaletteView.h"
#include "Player.h"
#include "ScoreboardView.h"
#include "TCProgressView.h"
#include "Weapon.h"
#include "World.h"
#include <Core/Bitmap.h>
#include <Core/ServerAddress.h>
#include <algorithm>

#include "Corpse.h"
#include "ILocalEntity.h"
#include "SmokeSpriteEntity.h"

#include "GameMap.h"
#include "GameMapWrapper.h"
#include "Weapon.h"
#include "World.h"

#include "NetClient.h"

DEFINE_SPADES_SETTING(cg_chatBeep, "1");
DEFINE_SPADES_SETTING(cg_alertSounds, "1");

DEFINE_SPADES_SETTING(cg_serverAlert, "1");

DEFINE_SPADES_SETTING(cg_skipDeadPlayersWhenDead, "1");

SPADES_SETTING(cg_playerName);

namespace spades {
	namespace client {
		namespace {
			int MapDelayPort() {
				const char *env = std::getenv("OPENSPADES_MAP_DELAY");
				if (env == nullptr || env[0] == '\0' || env[0] == '0')
					return 0;
				int port = std::atoi(env);
				if (port <= 0)
					port = 32886;
				return port;
			}

			// Accepts the client's ENet connection and sends no map. The client
			// stays on the connect splash until it loads a world itself.
			class MapDelayStub {
				ENetHost *host = nullptr;

			public:
				void Ensure(int port) {
					if (host || port <= 0)
						return;
					enet_initialize();
					ENetAddress addr;
					addr.host = ENET_HOST_ANY;
					addr.port = static_cast<enet_uint16>(port);
					host = enet_host_create(&addr, 4, 1, 0, 0);
					if (!host) {
						SPLog("Map delay stub failed to listen on %d", port);
						return;
					}
					if (enet_host_compress_with_range_coder(host) < 0)
						SPLog("Map delay stub range coder failed");
					SPLog("Map delay stub listening on %d", port);
				}
				void Service() {
					if (!host)
						return;
					ENetEvent ev;
					while (enet_host_service(host, &ev, 0) > 0) {
						if (ev.type == ENET_EVENT_TYPE_CONNECT)
							SPLog("Map delay stub accepted a client");
						else if (ev.type == ENET_EVENT_TYPE_RECEIVE)
							enet_packet_destroy(ev.packet);
					}
				}
			};

			MapDelayStub &Stub() {
				static MapDelayStub stub;
				return stub;
			}

			void ServiceMapDelay() {
				int port = MapDelayPort();
				if (port <= 0)
					return;
				Stub().Ensure(port);
				Stub().Service();
			}

			struct DelayState {
				const Client *owner = nullptr;
				int splash = 0;
				bool finalized = false;
				bool loaded = false;
				int worldFrames = 0;
			};

			DelayState &Delay() {
				static DelayState state;
				return state;
			}
		} // namespace

		void NoteMapDelaySplash(const Client *self) {
			if (MapDelayPort() <= 0)
				return;
			DelayState &d = Delay();
			if (d.owner != self) {
				d = DelayState();
				d.owner = self;
			}
			d.splash++;
			SPLog("Draw2DWithoutWorld frame %d", d.splash);
		}

		Client::Client(Handle<IRenderer> r, Handle<IAudioDevice> audioDev,
		               const ServerAddress &host, Handle<FontManager> fontManager)
		    : playerName(cg_playerName.operator std::string().substr(0, 15)),
		      logStream(nullptr),
		      hostname(host),
		      renderer(r),
		      audioDevice(audioDev),

		      time(0.f),
		      readyToClose(false),

		      worldSubFrame(0.f),
		      frameToRendererInit(5),
		      timeSinceInit(0.f),
		      hasLastTool(false),
		      lastPosSentTime(0.f),
		      lastAliveTime(0.f),
		      lastKills(0),
		      hasDelayedReload(false),
		      localFireVibrationTime(-1.f),
		      grenadeVibration(0.f),
		      grenadeVibrationSlow(0.f),
		      scoreboardVisible(false),
		      flashlightOn(false),
		      hitFeedbackIconState(0.f),
		      hitFeedbackFriendly(false),
		      focalLength(20.f),
		      targetFocalLength(20.f),
		      autoFocusEnabled(true),

		      inGameLimbo(false),
		      fontManager(fontManager),
		      alertDisappearTime(-10000.f),
		      lastMyCorpse(nullptr),
		      corpseSoftTimeLimit(30.f), // FIXME: this is not used
		      corpseSoftLimit(6),
		      corpseHardLimit(16),
		      nextScreenShotIndex(0),
		      nextMapShotIndex(0) {
			SPADES_MARK_FUNCTION();
			SPLog("Initializing...");
			SPLog("Client renderer %p", static_cast<void *>(renderer.GetPointerOrNull()));
			fpsLog.Arm();

			renderer->SetFogDistance(128.f);
			renderer->SetFogColor(MakeVector3(.8f, 1.f, 1.f));

			chatWindow = stmp::make_unique<ChatWindow>(this, &GetRenderer(),
			                                           &fontManager->GetGuiFont(), false);
			killfeedWindow =
			  stmp::make_unique<ChatWindow>(this, &GetRenderer(), &fontManager->GetGuiFont(), true);

			hurtRingView = stmp::make_unique<HurtRingView>(this);
			centerMessageView =
			  stmp::make_unique<CenterMessageView>(this, &fontManager->GetLargeFont());
			mapView = stmp::make_unique<MapView>(this, false);
			largeMapView = stmp::make_unique<MapView>(this, true);
			scoreboard = stmp::make_unique<ScoreboardView>(this);
			limbo = stmp::make_unique<LimboView>(this);
			paletteView = stmp::make_unique<PaletteView>(this);
			tcView = stmp::make_unique<TCProgressView>(*this);
			scriptedUI =
			  Handle<ClientUI>::New(renderer.GetPointerOrNull(), audioDev.GetPointerOrNull(),
			                        fontManager.GetPointerOrNull(), this);

			renderer->SetGameMap(nullptr);
		}

		void Client::SetWorld(spades::client::World *w) {
			SPADES_MARK_FUNCTION();

			if (world.get() == w) {
				return;
			}

			scriptedUI->CloseUI();

			RemoveAllCorpses();
			RemoveAllLocalEntities();

			lastHealth = 0;
			lastHurtTime = -100.f;
			hurtRingView->ClearAll();
			scoreboardVisible = false;
			flashlightOn = false;

			clientPlayers.clear();

			if (world) {
				world->SetListener(nullptr);
				renderer->SetGameMap(nullptr);
				audioDevice->SetGameMap(nullptr);
				world = nullptr;
				map = nullptr;
			}
			world.reset(w);
			if (world) {
				SPLog("World set");
				timedWorldFrames = 0;

				// initialize player view objects
				clientPlayers.resize(world->GetNumPlayerSlots());
				for (size_t i = 0; i < world->GetNumPlayerSlots(); i++) {
					auto p = world->GetPlayer(static_cast<unsigned int>(i));
					if (p) {
						clientPlayers[i] = Handle<ClientPlayer>::New(*p, *this);
					} else {
						clientPlayers[i] = nullptr;
					}
				}

				world->SetListener(this);
				map = world->GetMap();
				{
					PhaseTimer setMap("set-game-map");
					renderer->SetGameMap(map);
					audioDevice->SetGameMap(map.GetPointerOrNull());
				}
				SPLog("------ World Loaded ------");
				NetLog("------ World Loaded ------");
			} else {

				SPLog("World removed");
				NetLog("------ World Unloaded ------");
			}

			limbo->SetSelectedTeam(2);
			limbo->SetSelectedWeapon(RIFLE_WEAPON);

			worldSubFrame = 0.f;
			worldSetTime = time;
			inGameLimbo = false;
		}

		Client::~Client() {
			SPADES_MARK_FUNCTION();

			fpsLog.LogSession();

			NetLog("Disconnecting");

			DrawDisconnectScreen();

			if (logStream) {
				SPLog("Closing netlog");
				logStream.reset();
			}

			if (net) {
				SPLog("Disconnecting");
				net->Disconnect();
				net.reset();
			}

			SPLog("Disconnected");

			RemoveAllLocalEntities();
			RemoveAllCorpses();

			renderer->SetGameMap(nullptr);
			audioDevice->SetGameMap(nullptr);

			clientPlayers.clear();

			scriptedUI->ClientDestroyed();
			tcView.reset();
			limbo.reset();
			scoreboard.reset();
			mapView.reset();
			largeMapView.reset();
			chatWindow.reset();
			killfeedWindow.reset();
			paletteView.reset();
			centerMessageView.reset();
			hurtRingView.reset();
			world.reset();
		}

		/** Initiate an initialization which likely to take some time */
		void Client::DoInit() {
			PhaseTimer clientInit("client-init");
			{
				PhaseTimer rendererInit("renderer-init");
				renderer->Init();
			}
			{
			PhaseTimer assets("asset-register");
			SmokeSpriteEntity::Preload(renderer.GetPointerOrNull());

			renderer->RegisterImage("Textures/Fluid.png");
			renderer->RegisterImage("Textures/WaterExpl.png");
			renderer->RegisterImage("Gfx/White.tga");
			audioDevice->RegisterSound("Sounds/Weapons/Block/Build.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Impacts/FleshLocal1.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Impacts/FleshLocal2.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Impacts/FleshLocal3.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Impacts/FleshLocal4.opus");
			audioDevice->RegisterSound("Sounds/Misc/SwitchMapZoom.opus");
			audioDevice->RegisterSound("Sounds/Misc/OpenMap.opus");
			audioDevice->RegisterSound("Sounds/Misc/CloseMap.opus");
			audioDevice->RegisterSound("Sounds/Player/Flashlight.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep1.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep2.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep3.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep4.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep5.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep6.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep7.opus");
			audioDevice->RegisterSound("Sounds/Player/Footstep8.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade1.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade2.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade3.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade4.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade5.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade6.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade7.opus");
			audioDevice->RegisterSound("Sounds/Player/Wade8.opus");
			audioDevice->RegisterSound("Sounds/Player/Run1.opus");
			audioDevice->RegisterSound("Sounds/Player/Run2.opus");
			audioDevice->RegisterSound("Sounds/Player/Run3.opus");
			audioDevice->RegisterSound("Sounds/Player/Run4.opus");
			audioDevice->RegisterSound("Sounds/Player/Run5.opus");
			audioDevice->RegisterSound("Sounds/Player/Run6.opus");
			audioDevice->RegisterSound("Sounds/Player/Run7.opus");
			audioDevice->RegisterSound("Sounds/Player/Run8.opus");
			audioDevice->RegisterSound("Sounds/Player/Run9.opus");
			audioDevice->RegisterSound("Sounds/Player/Run10.opus");
			audioDevice->RegisterSound("Sounds/Player/Run11.opus");
			audioDevice->RegisterSound("Sounds/Player/Run12.opus");
			audioDevice->RegisterSound("Sounds/Player/Jump.opus");
			audioDevice->RegisterSound("Sounds/Player/Land.opus");
			audioDevice->RegisterSound("Sounds/Player/WaterJump.opus");
			audioDevice->RegisterSound("Sounds/Player/WaterLand.opus");
			audioDevice->RegisterSound("Sounds/Weapons/SwitchLocal.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Switch.opus");
			audioDevice->RegisterSound("Sounds/Weapons/Restock.opus");
			audioDevice->RegisterSound("Sounds/Weapons/RestockLocal.opus");
			audioDevice->RegisterSound("Sounds/Weapons/AimDownSightLocal.opus");
			renderer->RegisterImage("Gfx/Ball.png");
			renderer->RegisterModel("Models/Player/Dead.kv6");
			renderer->RegisterImage("Gfx/Spotlight.jpg");
			renderer->RegisterModel("Models/Weapons/Spade/Spade.kv6");
			renderer->RegisterModel("Models/Weapons/Block/Block2.kv6");
			renderer->RegisterModel("Models/Weapons/Grenade/Grenade.kv6");
			renderer->RegisterModel("Models/Weapons/SMG/Weapon.kv6");
			renderer->RegisterModel("Models/Weapons/SMG/WeaponNoMagazine.kv6");
			renderer->RegisterModel("Models/Weapons/SMG/Magazine.kv6");
			renderer->RegisterModel("Models/Weapons/Rifle/Weapon.kv6");
			renderer->RegisterModel("Models/Weapons/Rifle/WeaponNoMagazine.kv6");
			renderer->RegisterModel("Models/Weapons/Rifle/Magazine.kv6");
			renderer->RegisterModel("Models/Weapons/Shotgun/Weapon.kv6");
			renderer->RegisterModel("Models/Weapons/Shotgun/WeaponNoPump.kv6");
			renderer->RegisterModel("Models/Weapons/Shotgun/Pump.kv6");
			renderer->RegisterModel("Models/Player/Arm.kv6");
			renderer->RegisterModel("Models/Player/UpperArm.kv6");
			renderer->RegisterModel("Models/Player/LegCrouch.kv6");
			renderer->RegisterModel("Models/Player/TorsoCrouch.kv6");
			renderer->RegisterModel("Models/Player/Leg.kv6");
			renderer->RegisterModel("Models/Player/Torso.kv6");
			renderer->RegisterModel("Models/Player/Arms.kv6");
			renderer->RegisterModel("Models/Player/Head.kv6");
			renderer->RegisterModel("Models/MapObjects/Intel.kv6");
			renderer->RegisterModel("Models/MapObjects/CheckPoint.kv6");
			renderer->RegisterModel("Models/MapObjects/BlockCursorLine.kv6");
			renderer->RegisterModel("Models/MapObjects/BlockCursorSingle.kv6");
			renderer->RegisterImage("Gfx/Bullet/7.62mm.png");
			renderer->RegisterImage("Gfx/Bullet/9mm.png");
			renderer->RegisterImage("Gfx/Bullet/12gauge.png");
			renderer->RegisterImage("Gfx/CircleGradient.png");
			renderer->RegisterImage("Gfx/HurtSprite.png");
			renderer->RegisterImage("Gfx/HurtRing2.png");
			renderer->RegisterImage("Gfx/Intel.png");
			audioDevice->RegisterSound("Sounds/Feedback/Chat.opus");
			}

			if (mumbleLink.init())
				SPLog("Mumble linked");
			else
				SPLog("Mumble link failed");

			mumbleLink.setContext(hostname.ToString(false));
			mumbleLink.setIdentity(playerName);

			const char *offlineWorld = std::getenv("OPENSPADES_OFFLINE_WORLD");
			bool offline = offlineWorld != nullptr && offlineWorld[0] != '\0' &&
			               offlineWorld[0] != '0';
			if (!offline) {
				PhaseTimer connectPhase("connect");
				SPLog("Started connecting to '%s'", hostname.ToString(true).c_str());
				ServiceMapDelay();
				net = stmp::make_unique<NetClient>(this);
				net->Connect(hostname);
				// Pump the stub so the handshake completes before the splash
				// frames. No map packet is sent; Draw2DWithoutWorld keeps running.
				if (MapDelayPort() > 0) {
					for (int i = 0; i < 30; i++) {
						ServiceMapDelay();
						net->DoEvents(2);
					}
				}
			} else {
				SPLog("Offline world requested; not opening a connection");
			}

			// decide log file name
			std::string fn = hostname.ToString(false);
			std::string fn2;
			{
				time_t t;
				struct tm tm;
				::time(&t);
				tm = *localtime(&t);
				char buf[256];
				sprintf(buf, "%04d%02d%02d%02d%02d%02d_", tm.tm_year + 1900, tm.tm_mon + 1,
				        tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
				fn2 = buf;
			}
			for (size_t i = 0; i < fn.size(); i++) {
				char c = fn[i];
				if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
					fn2 += c;
				} else {
					fn2 += '_';
				}
			}
			fn2 = "NetLogs/" + fn2 + ".log";

			try {
				logStream = FileManager::OpenForWriting(fn2.c_str());
				SPLog("Netlog Started at '%s'", fn2.c_str());
			} catch (const std::exception &ex) {
				SPLog("Failed to open netlog file '%s' (%s)", fn2.c_str(), ex.what());
			}

			if (offline)
				InstallOfflineWorld();

			const char *testMap = std::getenv("OPENSPADES_LOAD_MAP");
			if (!offline && testMap != nullptr && testMap[0] != '\0') {
				try {
					SPLog("Test load map %s", testMap);
					std::unique_ptr<IStream> stream(FileManager::OpenForReading(testMap));
					Handle<GameMap> gameMap(GameMap::Load(stream.get()), false);
					renderer->SetGameMap(gameMap);
					SPLog("Test map loaded (%d x %d x %d)", gameMap->Width(), gameMap->Height(),
					      gameMap->Depth());
				} catch (const std::exception &ex) {
					SPLog("Test map load failed: %s", ex.what());
				}
			}
		}

		namespace {
			struct HandheldTourState {
				int phase = 0;
				int hold = 0;
				int entered = -1;
			};
			HandheldTourState g_handheldTour;
		} // namespace

		void Client::PrepareHandheldTour() {
			HandheldTourState &tour = g_handheldTour;
			gui::NoteTourPhase(tour.phase);
			if (tour.entered != tour.phase) {
				tour.entered = tour.phase;
				auto player = world->GetLocalPlayer();
				if (tour.phase == 3 && player && player->IsToolWeapon())
					player->GetWeapon().ReloadDone(1, 40);
				if (tour.phase == 4)
					scriptedUI->EnterClientMenu();
				else if (tour.phase == 5)
					scriptedUI->EnterChatLog();
				else if (tour.phase == 6)
					scriptedUI->EnterGlobalChatWindow();
				else if (tour.phase == 7 && player)
					player->SetTeam(2);
				else if (tour.phase == 8)
					scriptedUI->EnterControllerTest();
			}
			if (tour.phase <= 3 || tour.phase == 7)
				scriptedUI->CloseUI();
			if (tour.phase == 0) {
				inGameLimbo = true;
				scoreboardVisible = false;
				limbo->SetSelectedTeam(2);
				limbo->SetFocusIndex(0);
			} else if (tour.phase == 1) {
				inGameLimbo = true;
				scoreboardVisible = false;
				limbo->SetSelectedTeam(0);
				limbo->SetFocusIndex(4);
			} else if (tour.phase == 2) {
				inGameLimbo = false;
				scoreboardVisible = true;
			} else {
				inGameLimbo = false;
				scoreboardVisible = false;
			}
		}

		void Client::FinishHandheldTour() {
			HandheldTourState &tour = g_handheldTour;
			// The look probe needs several frames of the same first-person view.
			if (gui::LookProbeBusy())
				return;
			static const char *names[] = {"limbo-team", "limbo-weapon", "scoreboard", "hud-reload",
			                              "pause",      "chat-log",     "chat-say",   "hud-spectate",
			                              "controller-test"};
			if (tour.phase >= 9) {
				gui::RequestUiTourExit();
				return;
			}
			if (++tour.hold < 2)
				return;
			tour.hold = 0;
			gui::RequestUiShot(names[tour.phase]);
			tour.phase++;
			if (tour.phase >= 9)
				gui::RequestUiTourExit();
		}

		void Client::RunFrame(float dt) {
			SPADES_MARK_FUNCTION();

			lastFrameDt = dt;
			fpsCounter.MarkFrame();
			fpsLog.Frame();

			if (frameToRendererInit > 0) {
				// waiting for renderer initialization

				DrawStartupScreen();

				frameToRendererInit--;
				if (frameToRendererInit == 0) {
					DoInit();

				} else {
					return;
				}
			}

			timeSinceInit += std::min(dt, .03f);

			// update network
			if (net) {
				try {
					if (MapDelayPort() > 0) {
						for (int i = 0; i < 4; i++) {
							ServiceMapDelay();
							net->DoEvents(2);
						}
					} else if (net->GetStatus() == NetClientStatusConnected)
						net->DoEvents(0);
					else
						net->DoEvents(10);
				} catch (const std::exception &ex) {
					if (net->GetStatus() == NetClientStatusNotConnected) {
						SPLog("Disconnected because of error:\n%s", ex.what());
						NetLog("Disconnected because of error:\n%s", ex.what());
						throw;
					} else {
						SPLog("Exception while processing network packets (ignored):\n%s",
						      ex.what());
					}
				}
			}

			hurtRingView->Update(dt);
			centerMessageView->Update(dt);
			mapView->Update(dt);
			largeMapView->Update(dt);

			UpdateAutoFocus(dt);

			if (world) {
				// UpdateWorld sends packets. The offline world only draws.
				if (net)
					UpdateWorld(dt);
				mumbleLink.update(world->GetLocalPlayer().get_pointer());
			} else {
				renderer->SetFogColor(MakeVector3(0.f, 0.f, 0.f));
			}

			if (gui::UiTourMode() == "world" && world)
				PrepareHandheldTour();

			chatWindow->Update(dt);
			killfeedWindow->Update(dt);
			limbo->Update(dt);

			// The loading screen
			if (net && net->GetStatus() == NetClientStatusReceivingMap) {
				// Apply temporal smoothing on the progress value
				float progress = net->GetMapReceivingProgress();

				if (mapReceivingProgressSmoothed > progress) {
					mapReceivingProgressSmoothed = progress;
				} else {
					mapReceivingProgressSmoothed +=
					  (progress - mapReceivingProgressSmoothed) * (1.0 - powf(.05f, dt));
				}
			} else {
				mapReceivingProgressSmoothed = 0.0;
			}

			// CreateSceneDefinition also can be used for sounds
			SceneDefinition sceneDef = CreateSceneDefinition();
			lastSceneDef = sceneDef;
			UpdateMatrices();

			// Update sounds
			try {
				audioDevice->Respatialize(sceneDef.viewOrigin, sceneDef.viewAxis[2],
				                          sceneDef.viewAxis[1]);
			} catch (const std::exception &ex) {
				SPLog("Audio subsystem returned error (ignored):\n%s", ex.what());
			}

			if (MapDelayPort() > 0 && Delay().owner == this) {
				DelayState &d = Delay();
				if (d.splash >= 5 && !d.loaded && !world) {
					d.loaded = true;
					SPLog("Map delay elapsed; loading the world");
					InstallOfflineWorld();
				}
				if (world) {
					d.worldFrames++;
					SPLog("Map delay world frame %d", d.worldFrames);
					if (d.worldFrames >= 3)
						readyToClose = true;
				}
			}

			// render scene
			if (world && timedWorldFrames < 20) {
				char label[64];
				std::snprintf(label, sizeof(label), "first-frame %d", ++timedWorldFrames);
				{
					PhaseTimer firstFrame(label);
					DrawScene();
				}
				if (timedWorldFrames == 1)
					fpsLog.BeginPlay();
			} else {
				DrawScene();
			}

			// draw 2d
			Draw2D();

			// draw scripted GUI
			scriptedUI->RunFrame(dt);
			if (scriptedUI->WantsClientToBeClosed())
				readyToClose = true;
			if (gui::UiTourMode() == "world" && world)
				FinishHandheldTour();

			// reset all "delayed actions" (in case we forget to reset these)
			hasDelayedReload = false;

			time += dt;
		}

		void Client::InstallOfflineWorld() {
			SPADES_MARK_FUNCTION();
			const char *testMap = std::getenv("OPENSPADES_LOAD_MAP");
			if (testMap == nullptr || testMap[0] == '\0')
				testMap = "Maps/Title.vxl";
			SPLog("Offline world loading %s", testMap);
			std::unique_ptr<IStream> stream(FileManager::OpenForReading(testMap));
			Handle<GameMap> gameMap;
			{
				PhaseTimer offlineLoad("map-decode");
				gameMap = Handle<GameMap>(GameMap::Load(stream.get()), false);
			}

			auto properties = std::make_shared<GameProperties>(ProtocolVersion::v075);
			World *w = new World(properties);
			w->SetMap(gameMap);
			w->SetFogColor(IntVector3::Make(32, 48, 64));
			w->GetTeam(0).name = "Blue";
			w->GetTeam(1).name = "Green";
			w->GetTeam(2).name = "Spectator";

			auto mode = stmp::make_unique<CTFGameMode>();
			mode->SetCaptureLimit(10);
			for (int t = 0; t < 2; t++) {
				CTFGameMode::Team &team = mode->GetTeam(t);
				team.score = t;
				team.hasIntel = false;
				team.carrier = 0;
				team.flagPos = MakeVector3(128.f, 128.f, 30.f);
				team.basePos = team.flagPos;
			}
			w->SetMode(std::move(mode));

			int sx = 256, sy = 256, sz = 32;
			bool found = false;
			for (int y = 8; y < gameMap->Height() && !found; y += 8) {
				for (int x = 8; x < gameMap->Width() && !found; x += 8) {
					for (int z = gameMap->Depth() - 2; z >= 2; --z) {
						if (!gameMap->IsSolid(x, y, z) && !gameMap->IsSolid(x, y, z + 1) &&
						    gameMap->IsSolid(x, y, z - 1)) {
							sx = x;
							sy = y;
							sz = z;
							found = true;
							break;
						}
					}
				}
			}
			SPLog("Offline world spawn at %d %d %d", sx, sy, sz);
			Vector3 eye = MakeVector3(sx + 0.5f, sy + 0.5f, sz + 0.35f);
			auto player = stmp::make_unique<Player>(*w, 0, RIFLE_WEAPON, 0, eye,
			                                        IntVector3::Make(40, 80, 160));
			player->SetPosition(eye);
			player->SetOrientation(MakeVector3(1.f, 0.f, -0.2f).Normalize());
			w->SetPlayer(0, std::move(player));
			w->SetLocalPlayerIndex(0);
			SetWorld(w);
			scoreboardVisible = true;
			inGameLimbo = true;
			SPLog("Offline world ready");
		}

		static void RejectWhiteFrame(Bitmap &bmp) {
			int w = bmp.GetWidth();
			int h = bmp.GetHeight();
			const uint32_t *pix = bmp.GetPixels();
			int total = w * h;
			int white = 0;
			for (int i = 0; i < total; i++) {
				uint32_t p = pix[i];
				int r = p & 255;
				int g = (p >> 8) & 255;
				int b = (p >> 16) & 255;
				if (r >= 245 && g >= 245 && b >= 245)
					white++;
			}
			int pct = total > 0 ? white * 100 / total : 100;
			bool centerWhite = true;
			int x0 = std::max(0, w / 2 - 50);
			int y0 = std::max(0, h / 2 - 50);
			int x1 = std::min(w, w / 2 + 50);
			int y1 = std::min(h, h / 2 + 50);
			for (int y = y0; y < y1 && centerWhite; y++) {
				for (int x = x0; x < x1; x++) {
					uint32_t p = pix[y * w + x];
					int r = p & 255;
					int g = (p >> 8) & 255;
					int b = (p >> 16) & 255;
					if (r < 245 || g < 245 || b < 245) {
						centerWhite = false;
						break;
					}
				}
			}
			SPLog("In-game frame %dx%d near-white %d%% centerWhite %d", w, h, pct,
			      centerWhite ? 1 : 0);
			if (pct >= 85 || centerWhite) {
				SPRaise("In-game frame is mostly white (%d%% near-white)", pct);
			}
			SPLog("In-game frame accepted");
		}

		void Client::RunFrameLate(float dt) {
			SPADES_MARK_FUNCTION();

			// Well done!
			renderer->FrameDone();
			gui::ConsumeUiShot(*renderer);
			if (gui::UiTourShouldExit())
				gui::UiTourComplete();
			const char *offlineWorld = std::getenv("OPENSPADES_OFFLINE_WORLD");
			if (world && offlineWorld != nullptr && offlineWorld[0] != '\0' &&
			    offlineWorld[0] != '0' && gui::UiTourMode() != "world") {
				static int offlineFrames = 0;
				if (++offlineFrames == 2) {
					Handle<Bitmap> shot = renderer->ReadBitmap();
					RejectWhiteFrame(*shot);
					// Leave before the rest of the frame loop. A full map on
					// llvmpipe does not return from SIGTERM promptly.
					std::fflush(nullptr);
					std::_Exit(0);
				}
			}
			renderer->Flip();
		}

		bool Client::IsLimboViewActive() {
			if (world) {
				if (!world->GetLocalPlayer()) {
					return true;
				} else if (inGameLimbo) {
					return true;
				}
			}
			return false;
		}

		void Client::SpawnPressed() {
			WeaponType weap = limbo->GetSelectedWeapon();
			int team = limbo->GetSelectedTeam();
			inGameLimbo = false;
			if (team == 2)
				team = 255;

			if (!world->GetLocalPlayer() || world->GetLocalPlayer()->GetTeamId() >= 2) {
				// join
				if (team == 255) {
					// weaponId doesn't matter for spectators, but
					// NetClient doesn't like invalid weapon ID
					weap = WeaponType::RIFLE_WEAPON;
				}
				net->SendJoin(team, weap, playerName, lastKills);
			} else {
				Player &p = world->GetLocalPlayer().value();
				if (p.GetTeamId() != team) {
					net->SendTeamChange(team);
				}
				if (team != 2 && p.GetWeapon().GetWeaponType() != weap) {
					net->SendWeaponChange(weap);
				}
			}
		}

		void Client::ShowAlert(const std::string &contents, AlertType type) {
			float timeout;
			switch (type) {
				case AlertType::Notice: timeout = 2.5f; break;
				case AlertType::Warning: timeout = 3.f; break;
				case AlertType::Error: timeout = 3.f; break;
			}
			ShowAlert(contents, type, timeout);
		}

		void Client::ShowAlert(const std::string &contents, AlertType type, float timeout,
		                       bool quiet) {
			alertType = type;
			alertContents = contents;
			alertDisappearTime = time + timeout;
			alertAppearTime = time;

			if (type != AlertType::Notice && !quiet) {
				PlayAlertSound();
			}
		}

		void Client::PlayAlertSound() {
			Handle<IAudioChunk> chunk = audioDevice->RegisterSound("Sounds/Feedback/Alert.opus");
			AudioParam params;
			params.volume = (float)cg_alertSounds;
			audioDevice->PlayLocal(chunk.GetPointerOrNull(), params);
		}

		/** Records chat message/game events to the log file. */
		void Client::NetLog(const char *format, ...) {
			char buf[4096];
			va_list va;
			va_start(va, format);
			vsnprintf(buf, sizeof(buf), format, va);
			va_end(va);
			std::string str = buf;

			time_t t;
			struct tm tm;
			::time(&t);
			tm = *localtime(&t);

			std::string timeStr = asctime(&tm);

			// remove '\n' in the end of the result of asctime().
			timeStr.resize(timeStr.size() - 1);

			snprintf(buf, sizeof(buf), "%s %s\n", timeStr.c_str(), str.c_str());
			buf[sizeof(buf) - 1] = 0;

			std::string outStr = EscapeControlCharacters(buf);

			printf("%s", outStr.c_str());
			fflush(stdout);

			if (logStream) {
				logStream->Write(outStr);
				logStream->Flush();
			}
		}

#pragma mark - Snapshots

		void Client::TakeMapShot() {

			try {
				std::string name = MapShotPath();
				{
					std::unique_ptr<IStream> stream(FileManager::OpenForWriting(name.c_str()));
					try {
						const Handle<GameMap> &map = GetWorld()->GetMap();
						if (!map) {
							SPRaise("No map loaded");
						}
						map->Save(stream.get());
					} catch (...) {
						throw;
					}
				}

				std::string msg;
				msg = _Tr("Client", "Map saved: {0}", name);
				ShowAlert(msg, AlertType::Notice);
				SPLog("Map saved: %s", name.c_str());
			} catch (const Exception &ex) {
				std::string msg;
				msg = _Tr("Client", "Saving map failed: ");
				msg += ex.GetShortMessage();
				ShowAlert(msg, AlertType::Error);
				SPLog("Saving map failed: %s", ex.what());
			} catch (const std::exception &ex) {
				std::string msg;
				msg = _Tr("Client", "Saving map failed: ");
				msg += ex.what();
				ShowAlert(msg, AlertType::Error);
				SPLog("Saving map failed: %s", ex.what());
			}
		}

		std::string Client::MapShotPath() {
			char buf[256];
			for (int i = 0; i < 10000; i++) {
				sprintf(buf, "Mapshots/shot%04d.vxl", nextScreenShotIndex);
				if (FileManager::FileExists(buf)) {
					nextScreenShotIndex++;
					if (nextScreenShotIndex >= 10000)
						nextScreenShotIndex = 0;
					continue;
				}

				return buf;
			}

			SPRaise("No free file name");
		}

#pragma mark - Chat Messages

		void Client::PlayerSentChatMessage(Player &p, bool global, const std::string &msg) {
			{
				std::string s;
				if (global)
					//! Prefix added to global chat messages.
					//!
					//! Example: [Global] playername (Red) blah blah
					//!
					//! Crowdin warns that this string shouldn't be translated,
					//! but it actually can be.
					//! The extra whitespace is not a typo.
					s = _Tr("Client", "[Global] ");
				s += ChatWindow::TeamColorMessage(p.GetName(), p.GetTeamId());
				s += ": ";
				s += msg;
				chatWindow->AddMessage(s);
			}
			{
				std::string s;
				if (global)
					s = "[Global] ";
				s += p.GetName();
				s += ": ";
				s += msg;

				auto col = p.GetTeamId() < 2 ? world->GetTeam(p.GetTeamId()).color
				                             : IntVector3::Make(255, 255, 255);

				scriptedUI->RecordChatLog(
				  s, MakeVector4(col.x / 255.f, col.y / 255.f, col.z / 255.f, 0.8f));
			}
			if (global)
				NetLog("[Global] %s (%s): %s", p.GetName().c_str(),
				       world->GetTeam(p.GetTeamId()).name.c_str(), msg.c_str());
			else
				NetLog("[Team] %s (%s): %s", p.GetName().c_str(),
				       world->GetTeam(p.GetTeamId()).name.c_str(), msg.c_str());

			if (!IsMuted()) {
				Handle<IAudioChunk> chunk = audioDevice->RegisterSound("Sounds/Feedback/Chat.opus");
				AudioParam params;
				params.volume = (float)cg_chatBeep;
				audioDevice->PlayLocal(chunk.GetPointerOrNull(), params);
			}
		}

		void Client::ServerSentMessage(const std::string &msg) {
			NetLog("%s", msg.c_str());
			scriptedUI->RecordChatLog(msg, Vector4::Make(1.f, 1.f, 1.f, 0.8f));

			if (cg_serverAlert) {
				if (msg.substr(0, 3) == "N% ") {
					ShowAlert(msg.substr(3), AlertType::Notice);
					return;
				}
				if (msg.substr(0, 3) == "!% ") {
					ShowAlert(msg.substr(3), AlertType::Error);
					return;
				}
				if (msg.substr(0, 3) == "%% ") {
					ShowAlert(msg.substr(3), AlertType::Warning);
					return;
				}
				if (msg.substr(0, 3) == "C% ") {
					centerMessageView->AddMessage(msg.substr(3));
					return;
				}
			}

			chatWindow->AddMessage(msg);
		}

#pragma mark - Follow / Spectate

		void Client::FollowNextPlayer(bool reverse) {
			SPAssert(world->GetLocalPlayer());

			auto &localPlayer = *world->GetLocalPlayer();
			int myTeam = localPlayer.GetTeamId();

			bool localPlayerIsSpectator = localPlayer.IsSpectator();

			int nextId = FollowsNonLocalPlayer(GetCameraMode())
			               ? followedPlayerId
			               : world->GetLocalPlayerIndex().value();
			do {
				reverse ? --nextId : ++nextId;

				if (nextId >= static_cast<int>(world->GetNumPlayerSlots()))
					nextId = 0;
				if (nextId < 0)
					nextId = static_cast<int>(world->GetNumPlayerSlots() - 1);

				stmp::optional<Player &> p = world->GetPlayer(nextId);
				if (!p || p->IsSpectator()) {
					// Do not follow a non-existent player or spectator
					continue;
				}

				if (!localPlayerIsSpectator && p->GetTeamId() != myTeam) {
					continue;
				}

				if (!localPlayerIsSpectator && cg_skipDeadPlayersWhenDead && !p->IsAlive()) {
					// Skip dead players unless the local player is not a spectator
					continue;
				}

				if (p->GetFront().GetPoweredLength() < .01f) {
					// Do not follow a player with an invalid state
					continue;
				}

				break;
			} while (nextId != followedPlayerId);

			followedPlayerId = nextId;
			if (followedPlayerId == world->GetLocalPlayerIndex()) {
				followCameraState.enabled = false;
			} else {
				followCameraState.enabled = true;
			}
		}
	} // namespace client
} // namespace spades
