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
#include "ClientUI.as"

namespace spades {

    class ClientMenu : spades::ui::UIElement {
        private ClientUI @ui;
        private ClientUIHelper @helper;

        ClientMenu(ClientUI @ui) {
            super(ui.manager);
            @this.ui = ui;
            @this.helper = ui.helper;

            float winW = spades::UiPx(180.f);
            float row = spades::UiPx(32.f);
            float btnH = spades::UiPx(30.f);
            float winH = row * 6.f - spades::UiPx(2.f);
            float winX = (Manager.Renderer.ScreenWidth - winW) * 0.5f;
            float winY = (Manager.Renderer.ScreenHeight - winH) * 0.5f;

            {
                spades::ui::Label label(Manager);
                label.BackgroundColor = Vector4(0, 0, 0, 0.5f);
                label.Bounds =
                    AABB2(0.f, 0.f, Manager.Renderer.ScreenWidth, Manager.Renderer.ScreenHeight);
                AddChild(label);
            }

            {
                spades::ui::Label label(Manager);
                label.BackgroundColor = Vector4(0, 0, 0, 0.5f);
                label.Bounds = AABB2(winX - spades::UiPx(8.f), winY - spades::UiPx(8.f),
                                     winW + spades::UiPx(16.f), winH + spades::UiPx(16.f));
                AddChild(label);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Back to Game");
                button.Bounds = AABB2(winX, winY, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnBackToGame);
                AddChild(button);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Chat Log");
                button.Bounds = AABB2(winX, winY + row, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnChatLog);
                AddChild(button);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Setup");
                button.Bounds = AABB2(winX, winY + row * 2.f, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnSetup);
                AddChild(button);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Disconnect");
                button.Bounds = AABB2(winX, winY + row * 5.f, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnDisconnect);
                AddChild(button);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Show FPS");
                button.Bounds = AABB2(winX, winY + row * 3.f, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnToggleStats);
                AddChild(button);
            }
            {
                spades::ui::Button button(Manager);
                button.Caption = _Tr("Client", "Controller Test");
                button.Bounds = AABB2(winX, winY + row * 4.f, winW, btnH);
                @button.Activated = spades::ui::EventHandler(this.OnControllerTest);
                AddChild(button);
            }
            PromptSpec = "A|Select;B|Back;DPAD|Move";
        }

        void TourControllerTest() { OnControllerTest(null); }

        private void OnToggleStats(spades::ui::UIElement @) {
            ConfigItem stats("cg_stats", "0");
            stats = stats.IntValue == 0 ? 1 : 0;
        }

        private void OnControllerTest(spades::ui::UIElement @) {
            ControllerTestView view(Manager);
            view.Bounds = ui.manager.RootElement.Bounds;
            @view.Closed = spades::ui::EventHandler(this.OnControllerTestClosed);
            @ui.ActiveUI = view;
        }

        private void OnControllerTestClosed(spades::ui::UIElement @) {
            @ui.ActiveUI = ui.clientMenu;
        }

        private void OnBackToGame(spades::ui::UIElement @sender) { @ui.ActiveUI = null; }
        private void OnSetup(spades::ui::UIElement @sender) {
            PreferenceViewOptions opt;
            opt.GameActive = true;

            PreferenceView al(this, opt, ui.fontManager);
            al.Run();
        }
        private void OnChatLog(spades::ui::UIElement @sender) {
            @ui.ActiveUI = @ui.chatLogWindow;
            ui.chatLogWindow.ScrollToEnd();
        }
        private void OnDisconnect(spades::ui::UIElement @sender) { ui.shouldExit = true; }

        void HotKey(string key) {
            if (IsEnabled and key == "Escape") {
                @ui.ActiveUI = null;
            } else {
                UIElement::HotKey(key);
            }
        }
    }

}
