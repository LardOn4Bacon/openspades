/*
 Copyright (c) 2013 yvt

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

#include "GLProgramManager.h"
#include "GLDynamicLightShader.h"
#include "GLProgram.h"
#include "GLSettings.h"
#include "GLShader.h"
#include "GLShadowMapShader.h"
#include "GLShadowShader.h"
#include "IGLShadowMapRenderer.h"
#include <Core/Debug.h>
#include <Core/Exception.h>
#include <Core/FileManager.h>
#include <Core/Math.h>
#include <Core/Stopwatch.h>
#include <Core/TMPUtils.h>

namespace spades {
	namespace draw {
		GLProgramManager::GLProgramManager(IGLDevice &d, IGLShadowMapRenderer *smr,
		                                   GLSettings &settings)
		    : device(d), shadowMapRenderer(smr), settings(settings) {
			SPADES_MARK_FUNCTION();
		}

		GLProgramManager::~GLProgramManager() { SPADES_MARK_FUNCTION(); }

		GLProgram *GLProgramManager::RegisterProgram(const std::string &name) {
			SPADES_MARK_FUNCTION();

			auto it = programs.find(name);
			if (it == programs.end()) {
				auto program = CreateProgram(name);
				GLProgram *programPtr = program.get();

				programs[name] = std::move(program);

				return programPtr;
			} else {
				return it->second.get();
			}
		}

		GLShader *GLProgramManager::RegisterShader(const std::string &name) {
			SPADES_MARK_FUNCTION();

			auto it = shaders.find(name);
			if (it == shaders.end()) {
				auto shader = CreateShader(name);
				GLShader *shaderPtr = shader.get();

				shaders[name] = std::move(shader);

				return shaderPtr;
			} else {
				return it->second.get();
			}
		}

		static std::string ShaderFeatureDefines(GLSettings &settings) {
			std::string finalSource;
			if (settings.r_hdr) {
				finalSource += "#define USE_HDR 1\n";
				finalSource += "#define LINEAR_FRAMEBUFFER 1\n";
			} else {
				finalSource += "#define USE_HDR 0\n";
				finalSource += "#define LINEAR_FRAMEBUFFER 0\n";
			}
			if (settings.r_fogShadow) {
				finalSource += "#define USE_VOLUMETRIC_FOG 1\n";
			} else {
				finalSource += "#define USE_VOLUMETRIC_FOG 0\n";
			}
			if (settings.r_ssao) {
				finalSource += "#define USE_SSAO 1\n";
			} else {
				finalSource += "#define USE_SSAO 0\n";
			}
			if (settings.r_radiosity.operator int() >= 2) {
				finalSource += "#define USE_RADIOSITY 2\n";
			} else if (settings.r_radiosity.operator int() >= 1) {
				finalSource += "#define USE_RADIOSITY 1\n";
			} else {
				finalSource += "#define USE_RADIOSITY 0\n";
			}
			return finalSource;
		}

		static void AddShadowFiles(std::vector<std::string> &files, GLSettings &settings,
		                           bool variance, bool skipSSAO) {
			files.push_back(skipSSAO ? "Shaders/Shadow/CommonNoSSAO.fs"
			                         : "Shaders/Shadow/Common.fs");
			files.push_back("Shaders/Shadow/Common.vs");
			if (variance) {
				files.push_back("Shaders/Shadow/MapVariance.fs");
				files.push_back("Shaders/Shadow/MapVariance.vs");
			} else {
				files.push_back("Shaders/Shadow/Map.fs");
				files.push_back("Shaders/Shadow/Map.vs");
			}
			if (settings.r_modelShadows) {
				if (settings.r_sparseShadowMaps) {
					files.push_back("Shaders/Shadow/ModelSparse.fs");
					files.push_back("Shaders/Shadow/ModelSparse.vs");
				} else {
					files.push_back("Shaders/Shadow/Model.fs");
					files.push_back("Shaders/Shadow/Model.vs");
				}
			} else {
				files.push_back("Shaders/Shadow/ModelNull.fs");
				files.push_back("Shaders/Shadow/ModelNull.vs");
			}
			if (settings.r_radiosity) {
				files.push_back("Shaders/Shadow/MapRadiosity.fs");
				files.push_back("Shaders/Shadow/MapRadiosity.vs");
			} else {
				files.push_back("Shaders/Shadow/MapRadiosityNull.fs");
				files.push_back("Shaders/Shadow/MapRadiosityNull.vs");
			}
		}

		struct CoreStage {
			std::string helpers;
			std::string mains;
			void Add(const std::string &text) {
				if (text.find("void main") != std::string::npos)
					mains += "\n" + text;
				else
					helpers += "\n" + text;
			}
			std::string Source() const { return helpers + "\n" + mains; }
			bool Empty() const {
				return helpers.find_first_not_of(" \t\n") == std::string::npos &&
				       mains.find_first_not_of(" \t\n") == std::string::npos;
			}
		};

		std::unique_ptr<GLProgram> GLProgramManager::CreateProgramCore(const std::string &name) {
			SPADES_MARK_FUNCTION();
			SPLog("Loading GLSL program '%s' as one shader per stage", name.c_str());
			std::string text = FileManager::ReadAllBytes(name.c_str());
			std::vector<std::string> lines = SplitIntoLines(text);
			std::vector<std::string> files;

			for (size_t i = 0; i < lines.size(); i++) {
				std::string line = TrimSpaces(lines[i]);
				if (line.empty())
					break;
				if (line == "*shadow*")
					AddShadowFiles(files, settings, false, false);
				else if (line == "*shadow-lite*")
					AddShadowFiles(files, settings, false, true);
				else if (line == "*shadow-variance*")
					AddShadowFiles(files, settings, true, false);
				else if (line == "*dlight*") {
					files.push_back("Shaders/DynamicLight/Common.fs");
					files.push_back("Shaders/DynamicLight/Common.vs");
					files.push_back("Shaders/DynamicLight/MapNull.fs");
					files.push_back("Shaders/DynamicLight/MapNull.vs");
				} else if (line == "*shadowmap*") {
					files.push_back("Shaders/ShadowMap/Common.fs");
					files.push_back("Shaders/ShadowMap/Common.vs");
					files.push_back("Shaders/ShadowMap/Basic.fs");
					files.push_back("Shaders/ShadowMap/Basic.vs");
				} else if (line[0] == '*')
					SPRaise("Unknown special shader: %s", line.c_str());
				else if (line[0] == '#')
					continue;
				else
					files.push_back(line);
			}

			CoreStage vs, fs, gs;
			for (size_t i = 0; i < files.size(); i++) {
				std::string src = FileManager::ReadAllBytes(files[i].c_str());
				CoreStage *stage = &fs;
				if (files[i].find(".vs") != std::string::npos)
					stage = &vs;
				else if (files[i].find(".gs") != std::string::npos)
					stage = &gs;
				stage->Add(src);
			}

			auto p = stmp::make_unique<GLProgram>(&device, name);
			std::vector<std::unique_ptr<GLShader>> owned;
			auto attach = [&](const CoreStage &stage, const char *tag) {
				if (stage.Empty())
					return;
				GLShader::Type type = GLShader::FragmentShader;
				if (std::string(tag).find(".vs") != std::string::npos)
					type = GLShader::VertexShader;
				else if (std::string(tag).find(".gs") != std::string::npos)
					type = GLShader::GeometryShader;
				auto shader = stmp::make_unique<GLShader>(device, type);
				shader->AddSource(ShaderFeatureDefines(settings) + stage.Source());
				Stopwatch sw;
				shader->Compile();
				SPLog("Successfully compiled combined stage '%s' for '%s' in %.3fms", tag,
				      name.c_str(), sw.GetTime() * 1000.);
				p->Attach(*shader);
				owned.push_back(std::move(shader));
			};
			attach(vs, "combined.vs");
			attach(fs, "combined.fs");
			attach(gs, "combined.gs");
			Stopwatch sw;
			p->Link();
			SPLog("Successfully linked GLSL program '%s' in %.3fms", name.c_str(),
			      sw.GetTime() * 1000.);
			return p;
		}

		std::unique_ptr<GLProgram> GLProgramManager::CreateProgram(const std::string &name) {
			SPADES_MARK_FUNCTION();

			if (device.IsCoreProfile())
				return CreateProgramCore(name);

			SPLog("Loading GLSL program '%s'", name.c_str());
			std::string text = FileManager::ReadAllBytes(name.c_str());
			std::vector<std::string> lines = SplitIntoLines(text);

			auto p = stmp::make_unique<GLProgram>(&device, name);

			for (size_t i = 0; i < lines.size(); i++) {
				std::string text = TrimSpaces(lines[i]);
				if (text.empty())
					break; // TODO: Probably wrong, but unconfirmed

				if (text == "*shadow*") {
					std::vector<GLShader *> shaders =
					  GLShadowShader::RegisterShader(this, settings, false);
					for (GLShader *shader : shaders) {
						p->Attach(*shader);
					}
				} else if (text == "*shadow-lite*") {
					std::vector<GLShader *> shaders =
					  GLShadowShader::RegisterShader(this, settings, false, true);
					for (GLShader *shader : shaders) {
						p->Attach(*shader);
					}
				} else if (text == "*shadow-variance*") {
					std::vector<GLShader *> shaders =
					  GLShadowShader::RegisterShader(this, settings, true);
					for (GLShader *shader : shaders) {
						p->Attach(*shader);
					}
				} else if (text == "*dlight*") {
					std::vector<GLShader *> shaders = GLDynamicLightShader::RegisterShader(this);
					for (GLShader *shader : shaders) {
						p->Attach(*shader);
					}
				} else if (text == "*shadowmap*") {
					std::vector<GLShader *> shaders = GLShadowMapShader::RegisterShader(this);
					for (GLShader *shader : shaders) {
						p->Attach(*shader);
					}
				} else if (text[0] == '*') {
					SPRaise("Unknown special shader: %s", text.c_str());
				} else if (text[0] == '#') {
					// Comment line
				} else {
					auto shader = CreateShader(text);
					p->Attach(*shader);
				}
			}

			Stopwatch sw;
			p->Link();
			SPLog("Successfully linked GLSL program '%s' in %.3fms", name.c_str(),
			      sw.GetTime() * 1000.);
			return p;
		}

		std::unique_ptr<GLShader> GLProgramManager::CreateShader(const std::string &name) {
			SPADES_MARK_FUNCTION();

			SPLog("Loading GLSL shader '%s'", name.c_str());
			std::string text = FileManager::ReadAllBytes(name.c_str());
			GLShader::Type type;

			if (name.find(".fs") != std::string::npos) {
				type = GLShader::FragmentShader;
			} else if (name.find(".vs") != std::string::npos) {
				type = GLShader::VertexShader;
			} else if (name.find(".gs") != std::string::npos) {
				type = GLShader::GeometryShader;
			} else {
				SPRaise("Failed to determine the type of a shader: %s", name.c_str());
			}

			auto s = stmp::make_unique<GLShader>(device, type);

			std::string finalSource = ShaderFeatureDefines(settings);
			finalSource += text;

			s->AddSource(finalSource);

			Stopwatch sw;
			s->Compile();
			SPLog("Successfully compiled GLSL shader '%s' in %.3fms", name.c_str(),
			      sw.GetTime() * 1000.);
			return s;
		}
	} // namespace draw
} // namespace spades
