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

namespace spades {

    class PreferenceViewOptions {
        bool GameActive = false;
    }

    class PreferenceView : spades::ui::UIElement {
        private spades::ui::UIElement @owner;

        private PreferenceTab @[] tabs;
        float ContentsLeft, ContentsWidth;
        float ContentsTop, ContentsHeight;

        int SelectedTabIndex = 0;

        spades::ui::EventHandler @Closed;

        PreferenceView(spades::ui::UIElement @owner, PreferenceViewOptions @options,
                       FontManager @fontManager) {
            super(owner.Manager);
            @this.owner = owner;
            this.Bounds = owner.Bounds;
            ContentsWidth = spades::UiPx(800.f);
            ContentsLeft = (Manager.Renderer.ScreenWidth - ContentsWidth) * 0.5f;
            ContentsHeight = spades::UiPx(550.f);
            float bar = spades::ConsoleBarHeight(Manager.Renderer.ScreenHeight);
            float maxHeight = Manager.Renderer.ScreenHeight - bar - spades::UiPx(36.f);
            if (ContentsHeight > maxHeight)
                ContentsHeight = maxHeight;
            ContentsTop = (Manager.Renderer.ScreenHeight - bar - ContentsHeight) * 0.5f;
            PromptSpec = "A|Select;B|Back;LB|Tab;RB|Tab;DPAD|Move";

            {
                spades::ui::Label label(Manager);
                label.BackgroundColor = Vector4(0, 0, 0, 0.4f);
                label.Bounds = Bounds;
                AddChild(label);
            }
            {
                spades::ui::Label label(Manager);
                label.BackgroundColor = Vector4(0, 0, 0, 0.8f);
                label.Bounds = AABB2(0.f, ContentsTop - 13.f, Size.x, ContentsHeight + 27.f);
                AddChild(label);
            }

            // The settings list is built in the panel constructor. Give it the
            // panel size first, or the list stays 0x0 and the rows never draw.
            Vector2 panelSize(ContentsWidth - spades::UiPx(180.f),
                              ContentsHeight - spades::UiPx(20.f));
            AddTab(GameOptionsPanel(Manager, options, fontManager, panelSize),
                   _Tr("Preferences", "Game Options"));
            AddTab(ControlOptionsPanel(Manager, options, fontManager, panelSize),
                   _Tr("Preferences", "Controls"));
            AddTab(ControllerOptionsPanel(Manager, options, fontManager, panelSize),
                   _Tr("Preferences", "Controller"));
            AddTab(MiscOptionsPanel(Manager, options, fontManager), _Tr("Preferences", "Misc"));

            {
                PreferenceTabButton button(Manager);
                button.Caption = _Tr("Preferences", "Back");
                button.Bounds =
                    AABB2(ContentsLeft + spades::UiPx(10.f),
                          ContentsTop + spades::UiPx(10.f) + float(tabs.length) * spades::UiPx(32.f) +
                              spades::UiPx(5.f),
                          spades::UiPx(150.f), spades::UiPx(30.f));
                button.Alignment = Vector2(0.f, 0.5f);
                @button.Activated = spades::ui::EventHandler(this.OnClosePressed);
                AddChild(button);
            }

            UpdateTabs();
        }

        private void AddTab(spades::ui::UIElement @view, string caption) {
            PreferenceTab tab(this, view);
            int order = int(tabs.length);
            tab.TabButton.Bounds =
                AABB2(ContentsLeft + spades::UiPx(10.f),
                      ContentsTop + spades::UiPx(10.f) + float(order) * spades::UiPx(32.f),
                      spades::UiPx(150.f), spades::UiPx(30.f));
            tab.TabButton.Caption = caption;
            tab.View.Bounds = AABB2(ContentsLeft + spades::UiPx(170.f), ContentsTop + spades::UiPx(10.f),
                                    ContentsWidth - spades::UiPx(180.f),
                                    ContentsHeight - spades::UiPx(20.f));
            tab.View.Visible = false;
            @tab.TabButton.Activated = spades::ui::EventHandler(this.OnTabButtonActivated);
            AddChild(tab.View);
            AddChild(tab.TabButton);
            tabs.insertLast(tab);
        }

        private void OnTabButtonActivated(spades::ui::UIElement @sender) {
            for (uint i = 0; i < tabs.length; i++) {
                if (cast<spades::ui::UIElement>(tabs[i].TabButton) is sender) {
                    SelectedTabIndex = i;
                    UpdateTabs();
                }
            }
        }

        private void UpdateTabs() {
            for (uint i = 0; i < tabs.length; i++) {
                PreferenceTab @tab = tabs[i];
                bool selected = SelectedTabIndex == int(i);
                tab.TabButton.Toggled = selected;
                tab.View.Visible = selected;
            }
        }

        private void OnClosePressed(spades::ui::UIElement @sender) { Close(); }

        private void OnClosed() {
            if (Closed !is null)
                Closed(this);
        }

        void HotKey(string key) {
            if (key == "Escape") {
                Close();
            } else {
                UIElement::HotKey(key);
            }
        }

        bool GamepadPage(int dir) {
            int n = int(tabs.length);
            if (n <= 0)
                return false;
            int next = SelectedTabIndex + dir;
            if (next < 0)
                next = n - 1;
            if (next >= n)
                next = 0;
            TourSelectTab(next);
            return true;
        }

        void TourSelectTab(int index) {
            if (index < 0 or index >= int(tabs.length))
                return;
            SelectedTabIndex = index;
            UpdateTabs();
            Manager.FocusFirstIn(tabs[uint(index)].View);
        }

        void Render() {
            Vector2 pos = ScreenPosition;
            Vector2 size = Size;
            Renderer @r = Manager.Renderer;
            Image @img = r.RegisterImage("Gfx/White.tga");

            r.ColorNP = Vector4(1, 1, 1, 0.08f);
            r.DrawImage(img, AABB2(pos.x, pos.y + ContentsTop - 15.f, size.x, 1.f));
            r.DrawImage(img,
                        AABB2(pos.x, pos.y + ContentsTop + ContentsHeight + 15.f, size.x, 1.f));
            r.ColorNP = Vector4(1, 1, 1, 0.2f);
            r.DrawImage(img, AABB2(pos.x, pos.y + ContentsTop - 14.f, size.x, 1.f));
            r.DrawImage(img,
                        AABB2(pos.x, pos.y + ContentsTop + ContentsHeight + 14.f, size.x, 1.f));

            UIElement::Render();
        }

        void Close() {
            owner.Enable = true;
            @this.Parent = null;
            OnClosed();
        }

        void Run() {
            owner.Enable = false;
            owner.Parent.AddChild(this);
        }
    }

    class PreferenceTabButton : spades::ui::Button {
        PreferenceTabButton(spades::ui::UIManager @manager) {
            super(manager);
            Alignment = Vector2(0.f, 0.5f);
        }
        /*
        void Render() {
                Renderer@ renderer = Manager.Renderer;
                Vector2 pos = ScreenPosition;
                Vector2 size = Size;

                Vector4 color = Vector4(0.2f, 0.2f, 0.2f, 0.5f);
                if(Toggled or (Pressed and Hover)) {
                        color = Vector4(0.7f, 0.7f, 0.7f, 0.9f);
                }else if(Hover) {
                        color = Vector4(0.4f, 0.4f, 0.4f, 0.7f);
                }

                Font@ font = this.Font;
                string text = this.Caption;
                Vector2 txtSize = font.Measure(text);
                Vector2 txtPos;
                txtPos.y = pos.y + (size.y - txtSize.y) * 0.5f;

                font.DrawShadow(text, txtPos, 1.f,
                        color, Vector4(0.f, 0.f, 0.f, 0.4f));
        }*/
    }

    class PreferenceTab {
        spades::ui::UIElement @View;
        PreferenceTabButton @TabButton;

        PreferenceTab(PreferenceView @parent, spades::ui::UIElement @view) {
            @View = view;
            @TabButton = PreferenceTabButton(parent.Manager);
            TabButton.Toggle = true;
        }
    }

    class ConfigField : spades::ui::Field {
        ConfigItem @config;
        ConfigField(spades::ui::UIManager manager, string configName) {
            super(manager);
            @config = ConfigItem(configName);
            this.Text = config.StringValue;
        }

        void OnChanged() {
            Field::OnChanged();
            config = this.Text;
        }

        void ApplyPreset(string name) {
            if (name.length > 15)
                name = name.substr(0, 15);
            Text = name;
            config = name;
        }
    }

    class ConfigNumberFormatter {
        int digits;
        string suffix;
        string prefix;
        float prescale = 1;
        ConfigNumberFormatter(int digits, string suffix) {
            this.digits = digits;
            this.suffix = suffix;
            this.prefix = "";
        }
        ConfigNumberFormatter(int digits, string suffix, string prefix) {
            this.digits = digits;
            this.suffix = suffix;
            this.prefix = prefix;
        }
        ConfigNumberFormatter(int digits, string suffix, string prefix, float prescale) {
            this.digits = digits;
            this.suffix = suffix;
            this.prefix = prefix;
            this.prescale = prescale;
        }
        private string FormatInternal(float value) {
            if (value < 0.f) {
                return "-" + Format(-value);
            }

            value *= prescale;

            // do rounding
            float rounding = 0.5f;
            for (int i = digits; i > 0; i--)
                rounding *= 0.1f;
            value += rounding;

            int intPart = int(value);
            string s = ToString(intPart);
            if (digits > 0) {
                s += ".";
                for (int i = digits; i > 0; i--) {
                    value -= float(intPart);
                    value *= 10.f;
                    intPart = int(value);
                    if (intPart > 9)
                        intPart = 9;
                    s += ToString(intPart);
                }
            }
            s += suffix;
            return s;
        }
        string Format(float value) { return prefix + FormatInternal(value); }
    }

    class ConfigSlider : spades::ui::Slider {
        ConfigItem @config;
        float stepSize;
        spades::ui::Label @label;
        ConfigNumberFormatter @formatter;

        ConfigSlider(spades::ui::UIManager manager, string configName, float minValue,
                     float maxValue, float stepValue, ConfigNumberFormatter @formatter) {
            super(manager);
            @config = ConfigItem(configName);
            this.MinValue = minValue;
            this.MaxValue = maxValue;
            this.Value = Clamp(config.FloatValue, minValue, maxValue);
            this.stepSize = stepValue;
            @this.formatter = formatter;

            // compute large change
            int steps = int((maxValue - minValue) / stepValue);
            steps = (steps + 9) / 10;
            this.LargeChange = float(steps) * stepValue;

            @label = spades::ui::Label(Manager);
            label.Alignment = Vector2(1.f, 0.5f);
            AddChild(label);
            UpdateLabel();
        }

        void OnResized() {
            Slider::OnResized();
            label.Bounds = AABB2(Size.x, 0.f, 80.f, Size.y);
        }

        void UpdateLabel() { label.Text = formatter.Format(config.FloatValue); }

        void DoRounding() {
            float v = float(this.Value - this.MinValue);
            v = floor((v / stepSize) + 0.5) * stepSize;
            v += float(this.MinValue);
            this.Value = v;
        }

        void OnChanged() {
            Slider::OnChanged();
            DoRounding();
            config = this.Value;
            UpdateLabel();
        }
    }

    uint8 ToUpper(uint8 c) {
        if (c >= uint8(0x61) and c <= uint8(0x7a)) {
            return uint8(c - 0x61 + 0x41);
        } else {
            return c;
        }
    }
    class ConfigHotKeyField : spades::ui::UIElement {
        ConfigItem @config;
        private string configName;
        private bool hover;
        spades::ui::EventHandler @KeyBound;

        ConfigHotKeyField(spades::ui::UIManager manager, string configName) {
            super(manager);
            this.configName = configName;
            @config = ConfigItem(configName);
            IsMouseInteractive = true;
            GamepadFocusable = true;
        }

        bool GamepadActivate() {
            AcceptsFocus = true;
            @Manager.ActiveElement = this;
            return true;
        }

        string BoundKey {
            get { return config.StringValue; }
            set { config = value; }
        }

        void KeyDown(string key) {
            if (IsFocused) {
                if (key != "Escape") {
                    if (key == " ") {
                        key = "Space";
                    } else if (key == "BackSpace" or key == "Delete") {
                        key = ""; // unbind
                    }
                    config = key;
                    KeyBound(this);
                }
                @Manager.ActiveElement = null;
                AcceptsFocus = false;
            } else {
                UIElement::KeyDown(key);
            }
        }

        void MouseDown(spades::ui::MouseButton button, Vector2 clientPosition) {
            if (not AcceptsFocus) {
                AcceptsFocus = true;
                @Manager.ActiveElement = this;
                return;
            }
            if (IsFocused) {
                if (button == spades::ui::MouseButton::LeftMouseButton) {
                    config = "LeftMouseButton";
                } else if (button == spades::ui::MouseButton::RightMouseButton) {
                    config = "RightMouseButton";
                } else if (button == spades::ui::MouseButton::MiddleMouseButton) {
                    config = "MiddleMouseButton";
                } else if (button == spades::ui::MouseButton::MouseButton4) {
                    config = "MouseButton4";
                } else if (button == spades::ui::MouseButton::MouseButton5) {
                    config = "MouseButton5";
                }
                KeyBound(this);
                @Manager.ActiveElement = null;
                AcceptsFocus = false;
            }
        }

        void MouseEnter() { hover = true; }
        void MouseLeave() { hover = false; }

        void Render() {
            // render background
            Renderer @renderer = Manager.Renderer;
            Vector2 pos = ScreenPosition;
            Vector2 size = Size;
            Image @img = renderer.RegisterImage("Gfx/White.tga");
            renderer.ColorNP = Vector4(0.f, 0.f, 0.f, IsFocused ? 0.3f : 0.1f);
            renderer.DrawImage(img, AABB2(pos.x, pos.y, size.x, size.y));

            if (IsFocused) {
                renderer.ColorNP = Vector4(1.f, 1.f, 1.f, 0.2f);
            } else if (hover) {
                renderer.ColorNP = Vector4(1.f, 1.f, 1.f, 0.1f);
            } else {
                renderer.ColorNP = Vector4(1.f, 1.f, 1.f, 0.06f);
            }
            renderer.DrawImage(img, AABB2(pos.x, pos.y, size.x, 1.f));
            renderer.DrawImage(img, AABB2(pos.x, pos.y + size.y - 1.f, size.x, 1.f));
            renderer.DrawImage(img, AABB2(pos.x, pos.y + 1.f, 1.f, size.y - 2.f));
            renderer.DrawImage(img, AABB2(pos.x + size.x - 1.f, pos.y + 1.f, 1.f, size.y - 2.f));

            Font @font = this.Font;
            bool keyboardHint = not spades::KeyboardHintsHidden();
            string text = keyboardHint
                              ? (IsFocused ? _Tr("Preferences",
                                                 "Press Key to Bind or [Escape] to Cancel...")
                                           : config.StringValue)
                              : spades::PadMarkForKeySetting(configName);

            Vector4 color(1, 1, 1, 1);

            if (keyboardHint && IsFocused) {
                color.w = abs(sin(Manager.Time * 2.f));
            } else {
                AcceptsFocus = false;
            }

            if (keyboardHint) {
                if (text == " " or text == "Space") {
                    text = _Tr("Preferences", "Space");
                } else if (text.length == 0) {
                    text = _Tr("Preferences", "Unbound");
                    color.w *= 0.3f;
                } else if (text == "Shift") {
                    text = _Tr("Preferences", "Shift");
                } else if (text == "Control") {
                    text = _Tr("Preferences", "Control");
                } else if (text == "Meta") {
                    text = _Tr("Preferences", "Meta");
                } else if (text == "Alt") {
                    text = _Tr("Preferences", "Alt");
                } else if (text == "LeftMouseButton") {
                    text = _Tr("Preferences", "Left Mouse Button");
                } else if (text == "RightMouseButton") {
                    text = _Tr("Preferences", "Right Mouse Button");
                } else if (text == "MiddleMouseButton") {
                    text = _Tr("Preferences", "Middle Mouse Button");
                } else if (text == "MouseButton4") {
                    text = _Tr("Preferences", "Mouse Button 4");
                } else if (text == "MouseButton5") {
                    text = _Tr("Preferences", "Mouse Button 5");
                } else {
                    for (uint i = 0, len = text.length; i < len; i++)
                        text[i] = ToUpper(text[i]);
                }
                if (not spades::PaintKeyboardHint(text))
                    return;
            } else if (text.length == 0) {
                return;
            }

            Vector2 txtSize = font.Measure(text);
            Vector2 txtPos;
            txtPos = pos + (size - txtSize) * 0.5f;

            font.Draw(text, txtPos, 1.f, color);
        }
    }

    class ConfigSimpleToggleButton : spades::ui::RadioButton {
        ConfigItem @config;
        int value;
        ConfigSimpleToggleButton(spades::ui::UIManager manager, string caption, string configName,
                                 int value) {
            super(manager);
            @config = ConfigItem(configName);
            this.Caption = caption;
            this.value = value;
            this.Toggle = true;
            this.Toggled = config.IntValue == value;
        }

        void OnActivated() {
            RadioButton::OnActivated();
            this.Toggled = true;
            config = value;
        }

        void Render() {
            this.Toggled = config.IntValue == value;
            RadioButton::Render();
        }
    }

    class StandardPreferenceLayouterModel : spades::ui::ListViewModel {
        private spades::ui::UIElement @[] @items;
        StandardPreferenceLayouterModel(spades::ui::UIElement @[] @items) { @this.items = items; }
        int NumRows {
            get { return int(items.length); }
        }
        spades::ui::UIElement @CreateElement(int row) { return items[row]; }
        void RecycleElement(spades::ui::UIElement @elem) {}
    }

    string PadTokenLabel(string token) {
        if (token == "RightTrigger")
            return "RT";
        if (token == "LeftTrigger")
            return "LT";
        if (token == "LeftStick")
            return "L3";
        if (token == "RightStick")
            return "R3";
        if (token == "LeftShoulder")
            return "LB";
        if (token == "RightShoulder")
            return "RB";
        if (token == "DPadUp")
            return "D-pad up";
        if (token == "DPadDown")
            return "D-pad down";
        if (token == "DPadLeft")
            return "D-pad left";
        if (token == "DPadRight")
            return "D-pad right";
        if (token == "Paddle1" or token == "RightRear")
            return "Paddle 1";
        if (token == "Paddle2" or token == "LeftRear")
            return "Paddle 2";
        if (token == "Paddle3")
            return "Paddle 3";
        if (token == "Paddle4")
            return "Paddle 4";
        if (token.length == 0)
            return _Tr("Preferences", "Unbound");
        return token;
    }

    class ConfigPadBindField : spades::ui::UIElement {
        ConfigItem @config;
        private bool listening = false;
        spades::ui::EventHandler @Bound;

        ConfigPadBindField(spades::ui::UIManager @manager, string configName) {
            super(manager);
            @config = ConfigItem(configName);
            IsMouseInteractive = true;
            GamepadFocusable = true;
        }

        string Token {
            get { return config.StringValue; }
        }

        bool GamepadActivate() {
            listening = true;
            AcceptsFocus = true;
            @Manager.ActiveElement = this;
            SetPadBindCapture(true);
            return true;
        }

        void StopListen() {
            listening = false;
            SetPadBindCapture(false);
            AcceptsFocus = false;
            if (Manager.ActiveElement is this)
                @Manager.ActiveElement = null;
        }

        void RemoveToken(string token) {
            if (token.length == 0)
                return;
            array<string> @parts = SplitPlayerNamePresets(config.StringValue);
            string next = "";
            for (uint i = 0; i < parts.length; i++) {
                if (parts[i] == token)
                    continue;
                if (next.length > 0)
                    next += ",";
                next += parts[i];
            }
            if (next != config.StringValue)
                config = next;
        }

        void KeyDown(string key) {
            if (not listening) {
                UIElement::KeyDown(key);
                return;
            }
            if (key == "Escape") {
                StopListen();
                return;
            }
            if (key.length > 7 and key.substr(0, 7) == "PadBtn:") {
                config = key.substr(7);
                if (Bound !is null)
                    Bound(this);
                StopListen();
            }
        }

        void MouseDown(spades::ui::MouseButton button, Vector2 clientPosition) {
            if (button == spades::ui::MouseButton::LeftMouseButton)
                GamepadActivate();
        }

        void Render() {
            Renderer @renderer = Manager.Renderer;
            Vector2 pos = ScreenPosition;
            Vector2 size = Size;
            Image @img = renderer.RegisterImage("Gfx/White.tga");
            renderer.ColorNP = Vector4(0.f, 0.f, 0.f, listening ? 0.35f : 0.12f);
            renderer.DrawImage(img, AABB2(pos.x, pos.y, size.x, size.y));
            string text = listening ? _Tr("Preferences", "Press a button. Start cancels.")
                                    : PadTokenLabel(config.StringValue);
            if (not listening and config.StringValue.findFirst(",") >= 0)
                text = config.StringValue;
            Font.Draw(text, pos + Vector2(6.f, 6.f), 1.f, Vector4(1, 1, 1, 1));
        }
    }

    class LayoutPresetButton : spades::ui::RadioButton {
        int preset;
        ConfigItem @shown;
        LayoutPresetButton(spades::ui::UIManager manager, string caption, int preset) {
            super(manager);
            this.Caption = caption;
            this.preset = preset;
            this.Toggle = true;
            @shown = ConfigItem("cg_controlLayout");
            this.Toggled = shown.IntValue == preset;
        }
        void OnActivated() {
            RadioButton::OnActivated();
            ApplyControlLayout(preset);
            this.Toggled = true;
        }
        void Render() {
            this.Toggled = shown.IntValue == preset;
            RadioButton::Render();
        }
    }

    class StandardPreferenceLayouter {
        spades::ui::UIElement @Parent;
        private float FieldX = 250.f;
        private float FieldWidth = 310.f;
        private spades::ui::UIElement @[] items;
        private ConfigHotKeyField @[] hotkeyItems;
        private ConfigPadBindField @[] padItems;
        private FontManager @fontManager;

        StandardPreferenceLayouter(spades::ui::UIElement @parent, FontManager @fontManager) {
            @Parent = parent;
            @this.fontManager = fontManager;
            FieldX = spades::UiPx(250.f);
            FieldWidth = spades::UiPx(310.f);
        }

        private spades::ui::UIElement @CreateItem() {
            spades::ui::UIElement elem(Parent.Manager);
            elem.Size = Vector2(spades::UiPx(300.f), spades::UiPx(32.f));
            items.insertLast(elem);
            return elem;
        }

        private void OnKeyBound(spades::ui::UIElement @sender) {
            // unbind already bound key
            ConfigHotKeyField @bindField = cast<ConfigHotKeyField>(sender);
            string key = bindField.BoundKey;
            for (uint i = 0; i < hotkeyItems.length; i++) {
                ConfigHotKeyField @f = hotkeyItems[i];
                if (f !is bindField) {
                    if (f.BoundKey == key) {
                        f.BoundKey = "";
                    }
                }
            }
        }

        void AddLayoutPresets() {
            spades::ui::UIElement @container = CreateItem();
            spades::ui::Label label(Parent.Manager);
            label.Text = _Tr("Preferences", "Layout");
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(240.f), spades::UiPx(32.f));
            container.AddChild(label);
            array<string> captions = {_Tr("Preferences", "Default"),
                                      _Tr("Preferences", "Flick + gyro"),
                                      _Tr("Preferences", "Gyro on aim")};
            for (uint i = 0; i < captions.length; ++i) {
                LayoutPresetButton field(Parent.Manager, captions[i], int(i));
                field.Bounds = AABB2(FieldX + FieldWidth / captions.length * i, 1.f,
                                     FieldWidth / captions.length, spades::UiPx(30.f));
                container.AddChild(field);
            }
        }

        void AddHeading(string text) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = text;
            label.Alignment = Vector2(0.f, 1.f);
            @label.Font = fontManager.HeadingFont;
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(300.f), spades::UiPx(32.f));
            container.AddChild(label);
        }

        ConfigField @AddInputField(string caption, string configName, bool enabled = true) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = caption;
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(300.f), spades::UiPx(32.f));
            container.AddChild(label);

            ConfigField field(Parent.Manager, configName);
            field.Bounds = AABB2(FieldX, 1.f, FieldWidth, spades::UiPx(30.f));
            field.Enable = enabled;
            container.AddChild(field);

            return field;
        }

        void AddPlayerNamePresets(ConfigField @field) {
            array<string> @presets =
                SplitPlayerNamePresets(ConfigItem("cg_playerNamePresets", "").StringValue);
            for (uint i = 0; i < presets.length; i++) {
                spades::ui::UIElement @container = CreateItem();
                PlayerNamePresetButton button(Parent.Manager, presets[i]);
                button.Bounds = AABB2(FieldX, 1.f, FieldWidth, spades::UiPx(30.f));
                @button.chosen = PlayerNameChosen(field.ApplyPreset);
                container.AddChild(button);
            }
        }

        ConfigSlider
            @AddSliderField(string caption, string configName, float minRange, float maxRange,
                            float step, ConfigNumberFormatter @formatter, bool enabled = true) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = caption;
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(300.f), spades::UiPx(32.f));
            container.AddChild(label);

            ConfigSlider slider(Parent.Manager, configName, minRange, maxRange, step, formatter);
            slider.Bounds = AABB2(FieldX, spades::UiPx(8.f), FieldWidth - spades::UiPx(80.f),
                                  spades::UiPx(16.f));
            slider.Enable = enabled;
            container.AddChild(slider);

            return slider;
        }

        ConfigSlider @AddVolumeSlider(string caption, string configName) {
            return AddSliderField(caption, configName, 0, 1, 0.01, ConfigNumberFormatter(0, "%", "", 100));
        }

        void AddControl(string caption, string configName, bool enabled = true) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = caption;
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(300.f), spades::UiPx(32.f));
            container.AddChild(label);

            ConfigHotKeyField field(Parent.Manager, configName);
            field.Bounds = AABB2(FieldX, 1.f, FieldWidth, spades::UiPx(30.f));
            field.Enable = enabled;
            container.AddChild(field);

            @field.KeyBound = spades::ui::EventHandler(OnKeyBound);
            hotkeyItems.insertLast(field);
        }

        void AddPadControl(string caption, string configName) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = caption;
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(240.f), spades::UiPx(32.f));
            container.AddChild(label);

            ConfigPadBindField field(Parent.Manager, configName);
            field.Bounds = AABB2(FieldX, 1.f, FieldWidth, spades::UiPx(30.f));
            @field.Bound = spades::ui::EventHandler(this.OnPadBound);
            container.AddChild(field);
            padItems.insertLast(field);
        }

        void AddCallbackButton(string caption, spades::ui::EventHandler @handler) {
            spades::ui::UIElement @container = CreateItem();
            spades::ui::Button button(Parent.Manager);
            button.Caption = caption;
            button.Bounds = AABB2(FieldX, 1.f, FieldWidth, spades::UiPx(30.f));
            @button.Activated = handler;
            container.AddChild(button);
        }

        private void OnPadBound(spades::ui::UIElement @sender) {
            ConfigPadBindField @bound = cast<ConfigPadBindField>(sender);
            if (bound is null)
                return;
            string token = bound.Token;
            for (uint i = 0; i < padItems.length; i++) {
                if (padItems[i] !is bound)
                    padItems[i].RemoveToken(token);
            }
        }

        void AddChoiceField(string caption, string configName, array<string> labels,
                            array<int> values, bool enabled = true) {
            spades::ui::UIElement @container = CreateItem();

            spades::ui::Label label(Parent.Manager);
            label.Text = caption;
            label.Alignment = Vector2(0.f, 0.5f);
            label.Bounds = AABB2(spades::UiPx(10.f), 0.f, spades::UiPx(300.f), spades::UiPx(32.f));
            container.AddChild(label);

            for (uint i = 0; i < labels.length; ++i) {
                ConfigSimpleToggleButton field(Parent.Manager, labels[i], configName, values[i]);
                field.Bounds = AABB2(FieldX + FieldWidth / labels.length * i, 1.f,
                                     FieldWidth / labels.length, spades::UiPx(30.f));
                field.Enable = enabled;
                container.AddChild(field);
            }
        }

        void AddToggleField(string caption, string configName, bool enabled = true) {
            AddChoiceField(caption, configName,
                           array<string> = {_Tr("Preferences", "ON"), _Tr("Preferences", "OFF")},
                           array<int> = {1, 0}, enabled);
        }

        void AddPlusMinusField(string caption, string configName, bool enabled = true) {
            AddChoiceField(caption, configName,
                           array<string> = {_Tr("Preferences", "ON"),
                                            _Tr("Preferences", "REVERSED"),
                                            _Tr("Preferences", "OFF")},
                           array<int> = {1, -1, 0}, enabled);
        }

        void FinishLayout() {
            spades::ui::ListView list(Parent.Manager);
            @list.Model = StandardPreferenceLayouterModel(items);
            list.RowHeight = spades::UiPx(32.f);
            list.Bounds = AABB2(0.f, 0.f, Parent.Size.x, Parent.Size.y);
            Parent.AddChild(list);
        }
    }

    class GameOptionsPanel : spades::ui::UIElement {
        GameOptionsPanel(spades::ui::UIManager @manager, PreferenceViewOptions @options,
                         FontManager @fontManager, Vector2 panelSize) {
            super(manager);
            this.Size = panelSize;

            StandardPreferenceLayouter layouter(this, fontManager);
            layouter.AddHeading(_Tr("Preferences", "Player Information"));
            ConfigField @nameField = layouter.AddInputField(
                _Tr("Preferences", "Player Name"), "cg_playerName", not options.GameActive);
            nameField.MaxLength = 15;
            nameField.DenyNonAscii = true;
            if (not options.GameActive)
                layouter.AddPlayerNamePresets(nameField);

            layouter.AddHeading(_Tr("Preferences", "Effects"));
            layouter.AddToggleField(_Tr("Preferences", "Blood"), "cg_blood");
            layouter.AddToggleField(_Tr("Preferences", "Ejecting Brass"), "cg_ejectBrass");
            layouter.AddToggleField(_Tr("Preferences", "Ragdoll"), "cg_ragdoll");
            layouter.AddToggleField(_Tr("Preferences", "Animations"), "cg_animations");
            layouter.AddChoiceField(_Tr("Preferences", "Camera Shake"), "cg_shake",
                                    array<string> = {_Tr("Preferences", "MORE"),
                                                     _Tr("Preferences", "NORMAL"),
                                                     _Tr("Preferences", "OFF")},
                                    array<int> = {2, 1, 0});
            layouter.AddChoiceField(_Tr("Preferences", "Particles"), "cg_particles",
                                    array<string> = {_Tr("Preferences", "NORMAL"),
                                                     _Tr("Preferences", "LESS"),
                                                     _Tr("Preferences", "OFF")},
                                    array<int> = {2, 1, 0});

            layouter.AddHeading(_Tr("Preferences", "Feedbacks"));
            layouter.AddVolumeSlider(_Tr("Preferences", "Chat Notify Sounds"), "cg_chatBeep");
            layouter.AddToggleField(_Tr("Preferences", "Hit Indicator"), "cg_hitIndicator");
            layouter.AddToggleField(_Tr("Preferences", "Show Alerts"), "cg_alerts");
            layouter.AddVolumeSlider(_Tr("Preferences", "Alert Sounds"), "cg_alertSounds");

            layouter.AddHeading(_Tr("Preferences", "AoS 0.75/0.76 Compatibility"));
            layouter.AddToggleField(_Tr("Preferences", "Allow Unicode"), "cg_unicode");
            layouter.AddToggleField(_Tr("Preferences", "Server Alert"), "cg_serverAlert");

            layouter.AddHeading(_Tr("Preferences", "Misc"));
            layouter.AddSliderField(_Tr("Preferences", "Field of View"), "cg_fov", 45, 90, 1,
                                    ConfigNumberFormatter(0, " deg"));
            layouter.AddSliderField(_Tr("Preferences", "Minimap size"), "cg_minimapSize", 128, 256,
                                    8, ConfigNumberFormatter(0, " px"));
            layouter.AddToggleField(_Tr("Preferences", "Show Statistics"), "cg_stats");
            layouter.FinishLayout();
        }
    }

    class ControlOptionsPanel : spades::ui::UIElement {
        ControlOptionsPanel(spades::ui::UIManager @manager, PreferenceViewOptions @options,
                            FontManager @fontManager, Vector2 panelSize) {
            super(manager);
            this.Size = panelSize;

            StandardPreferenceLayouter layouter(this, fontManager);
            layouter.AddHeading(_Tr("Preferences", "Weapons/Tools"));
            layouter.AddControl(_Tr("Preferences", "Attack"), "cg_keyAttack");
            layouter.AddControl(_Tr("Preferences", "Alt. Attack"), "cg_keyAltAttack");
            layouter.AddToggleField(_Tr("Preferences", "Hold Aim Down Sight"),
                                    "cg_holdAimDownSight");
            layouter.AddSliderField(_Tr("Preferences", "Mouse Sensitivity"), "cg_mouseSensitivity",
                                    0.1, 10, 0.1, ConfigNumberFormatter(1, "x"));
            layouter.AddSliderField(_Tr("Preferences", "ADS Mouse Sens. Scale"),
                                    "cg_zoomedMouseSensScale", 0.05, 3, 0.05,
                                    ConfigNumberFormatter(2, "x"));
            layouter.AddSliderField(_Tr("Preferences", "Exponential Power"), "cg_mouseExpPower",
                                    0.5, 1.5, 0.02, ConfigNumberFormatter(2, "", "^"));
            layouter.AddToggleField(_Tr("Preferences", "Invert Y-axis Mouse Input"),
                                    "cg_invertMouseY");
            layouter.AddControl(_Tr("Preferences", "Reload"), "cg_keyReloadWeapon");
            layouter.AddControl(_Tr("Preferences", "Capture Color"), "cg_keyCaptureColor");
            layouter.AddControl(_Tr("Preferences", "Equip Spade"), "cg_keyToolSpade");
            layouter.AddControl(_Tr("Preferences", "Equip Block"), "cg_keyToolBlock");
            layouter.AddControl(_Tr("Preferences", "Equip Weapon"), "cg_keyToolWeapon");
            layouter.AddControl(_Tr("Preferences", "Equip Grenade"), "cg_keyToolGrenade");
            layouter.AddControl(_Tr("Preferences", "Last Used Tool"), "cg_keyLastTool");
            layouter.AddPlusMinusField(_Tr("Preferences", "Switch Tools by Wheel"),
                                       "cg_switchToolByWheel");

            layouter.AddHeading(_Tr("Preferences", "Movement"));
            layouter.AddControl(_Tr("Preferences", "Walk Forward"), "cg_keyMoveForward");
            layouter.AddControl(_Tr("Preferences", "Backpedal"), "cg_keyMoveBackward");
            layouter.AddControl(_Tr("Preferences", "Move Left"), "cg_keyMoveLeft");
            layouter.AddControl(_Tr("Preferences", "Move Right"), "cg_keyMoveRight");
            layouter.AddControl(_Tr("Preferences", "Crouch"), "cg_keyCrouch");
            layouter.AddControl(_Tr("Preferences", "Sneak"), "cg_keySneak");
            layouter.AddControl(_Tr("Preferences", "Jump"), "cg_keyJump");
            layouter.AddControl(_Tr("Preferences", "Sprint"), "cg_keySprint");

            layouter.AddHeading(_Tr("Preferences", "Misc"));
            layouter.AddControl(_Tr("Preferences", "Minimap Scale"), "cg_keyChangeMapScale");
            layouter.AddControl(_Tr("Preferences", "Toggle Map"), "cg_keyToggleMapZoom");
            layouter.AddControl(_Tr("Preferences", "Flashlight"), "cg_keyFlashlight");
            layouter.AddControl(_Tr("Preferences", "Global Chat"), "cg_keyGlobalChat");
            layouter.AddControl(_Tr("Preferences", "Team Chat"), "cg_keyTeamChat");
            layouter.AddControl(_Tr("Preferences", "Limbo Menu"), "cg_keyLimbo");
            layouter.AddControl(_Tr("Preferences", "Save Map"), "cg_keySaveMap");
            layouter.AddControl(_Tr("Preferences", "Save Sceneshot"), "cg_keySceneshot");
            layouter.AddControl(_Tr("Preferences", "Save Screenshot"), "cg_keyScreenshot");

            layouter.FinishLayout();
        }
    }

    class MiscOptionsPanel : spades::ui::UIElement {
        spades::ui::Label @msgLabel;
        spades::ui::Button @enableButton;

        private ConfigItem cl_showStartupWindow("cl_showStartupWindow");

        MiscOptionsPanel(spades::ui::UIManager @manager, PreferenceViewOptions @options,
                         FontManager @fontManager) {
            super(manager);

            {
                spades::ui::Button e(Manager);
                e.Bounds = AABB2(10.f, 10.f, 400.f, spades::UiPx(30.f));
                e.Caption = _Tr("Preferences", "Enable Startup Window");
                @e.Activated = spades::ui::EventHandler(this.OnEnableClicked);
                AddChild(e);
                @enableButton = e;
            }

            {
                spades::ui::Label label(Manager);
                label.Bounds = AABB2(10.f, 50.f, 0.f, 0.f);
                label.Text = "Hoge";
                AddChild(label);
                @msgLabel = label;
            }

            UpdateState();
        }

        void UpdateState() {
            bool enabled = cl_showStartupWindow.IntValue != 0;

            msgLabel.Text = enabled
                                ? _Tr("Preferences",
                                      "Quit and restart OpenSpades to access the startup window.")
                                : _Tr("Preferences",
                                      "Some settings only can be changed in the startup window.");
            enableButton.Enable = not enabled;
        }

        private void OnEnableClicked(spades::ui::UIElement @) {
            cl_showStartupWindow.IntValue = 1;
            UpdateState();
        }
    }

    class ControllerTestView : spades::ui::UIElement {
        spades::ui::EventHandler @Closed;
        private string body;

        ControllerTestView(spades::ui::UIManager @manager) {
            super(manager);
            spades::ui::Button back(manager);
            back.Caption = _Tr("Preferences", "Back");
            back.Bounds = AABB2(spades::UiPx(40.f), spades::UiPx(40.f), spades::UiPx(160.f),
                                spades::UiPx(30.f));
            @back.Activated = spades::ui::EventHandler(this.OnBack);
            AddChild(back);
            PromptSpec = "A|Select;B|Back";
        }

        void OnBack(spades::ui::UIElement @) { RequestClose(); }

        void RequestClose() {
            if (Closed !is null)
                Closed(this);
        }

        void HotKey(string key) {
            if (key == "Escape")
                RequestClose();
            else
                UIElement::HotKey(key);
        }

        void Render() {
            body = GetPadDebugText();
            Renderer @renderer = Manager.Renderer;
            Image @img = renderer.RegisterImage("Gfx/White.tga");
            renderer.ColorNP = Vector4(0.f, 0.f, 0.f, 0.82f);
            renderer.DrawImage(img, ScreenBounds);
            Font @font = Font;
            font.Draw("Controller test. Press every button, including the rear paddles.",
                      ScreenPosition + Vector2(spades::UiPx(40.f), spades::UiPx(90.f)), 1.f,
                      Vector4(1, 1, 1, 1));
            font.Draw("B or Start leaves this screen. The same lines are in SystemMessages.log.",
                      ScreenPosition + Vector2(spades::UiPx(40.f), spades::UiPx(114.f)), 1.f,
                      Vector4(1, 1, 1, 0.8));
            float y = spades::UiPx(160.f);
            string rest = body;
            while (rest.length > 0 and y < Size.y - 20.f) {
                int nl = rest.findFirst("\n");
                string line = nl < 0 ? rest : rest.substr(0, uint(nl));
                font.Draw(line, ScreenPosition + Vector2(spades::UiPx(40.f), y), 1.f,
                          Vector4(1, 0.9, 0.4, 1));
                y += spades::UiPx(22.f);
                if (nl < 0)
                    break;
                rest = rest.substr(uint(nl + 1));
            }
            UIElement::Render();
        }
    }

    class ControllerOptionsPanel : spades::ui::UIElement {
        private ControllerTestView @testView;

        ControllerOptionsPanel(spades::ui::UIManager @manager, PreferenceViewOptions @options,
                               FontManager @fontManager, Vector2 panelSize) {
            super(manager);
            this.Size = panelSize;
            StandardPreferenceLayouter layouter(this, fontManager);
            layouter.AddLayoutPresets();
            layouter.AddHeading(_Tr("Preferences", "Sticks"));
            layouter.AddSliderField(_Tr("Preferences", "Look sensitivity"), "cg_gamepadSensitivity",
                                    0.2, 3.0, 0.1, ConfigNumberFormatter(1, "x"));
            layouter.AddSliderField(_Tr("Preferences", "Deadzone"), "cg_gamepadDeadzone", 0.0, 0.5,
                                    0.01, ConfigNumberFormatter(2, ""));
            layouter.AddSliderField(_Tr("Preferences", "Look curve"), "cg_gamepadAimExponent", 1.0,
                                    3.0, 0.1, ConfigNumberFormatter(1, ""));
            layouter.AddToggleField(_Tr("Preferences", "Swap sticks"), "cg_gamepadSwapSticks");
            layouter.AddHeading(_Tr("Preferences", "Gyro"));
            layouter.AddChoiceField(_Tr("Preferences", "Gyro"), "cg_gyroMode",
                                    array<string> = {_Tr("Preferences", "Off"),
                                                     _Tr("Preferences", "Always"),
                                                     _Tr("Preferences", "Aim"),
                                                     _Tr("Preferences", "Toggle"),
                                                     _Tr("Preferences", "Hold")},
                                    array<int> = {0, 1, 2, 3, 4});
            layouter.AddSliderField(_Tr("Preferences", "Gyro sensitivity"), "cg_gyroSensitivity",
                                    0.2, 4.0, 0.1, ConfigNumberFormatter(1, "x"));
            layouter.AddSliderField(_Tr("Preferences", "Gyro deadzone"), "cg_gyroDeadzone", 0.0,
                                    0.2, 0.01, ConfigNumberFormatter(2, ""));
            layouter.AddSliderField(_Tr("Preferences", "Gyro smoothing"), "cg_gyroSmooth", 0.0, 0.9,
                                    0.05, ConfigNumberFormatter(2, ""));
            layouter.AddToggleField(_Tr("Preferences", "Invert yaw"), "cg_gyroInvertYaw");
            layouter.AddToggleField(_Tr("Preferences", "Invert pitch"), "cg_gyroInvertPitch");
            layouter.AddChoiceField(_Tr("Preferences", "Gyro space"), "cg_gyroSpace",
                                    array<string> = {_Tr("Preferences", "Local"),
                                                     _Tr("Preferences", "Player")},
                                    array<int> = {0, 1});
            layouter.AddPadControl(_Tr("Preferences", "Gyro button"), "cg_padGyro");
            layouter.AddHeading(_Tr("Preferences", "Flick stick"));
            layouter.AddToggleField(_Tr("Preferences", "Flick stick"), "cg_flickStick");
            layouter.AddSliderField(_Tr("Preferences", "Flick time"), "cg_flickTime", 0.0, 0.3,
                                    0.01, ConfigNumberFormatter(2, "s"));
            layouter.AddHeading(_Tr("Preferences", "Buttons"));
            layouter.AddPadControl(_Tr("Preferences", "Fire"), "cg_padAttack");
            layouter.AddPadControl(_Tr("Preferences", "Aim down sights"), "cg_padAltAttack");
            layouter.AddPadControl(_Tr("Preferences", "Jump"), "cg_padJump");
            layouter.AddPadControl(_Tr("Preferences", "Crouch"), "cg_padCrouch");
            layouter.AddPadControl(_Tr("Preferences", "Sprint"), "cg_padSprint");
            layouter.AddPadControl(_Tr("Preferences", "Reload"), "cg_padReload");
            layouter.AddPadControl(_Tr("Preferences", "Next tool"), "cg_padToolNext");
            layouter.AddPadControl(_Tr("Preferences", "Previous tool"), "cg_padToolPrev");
            layouter.AddPadControl(_Tr("Preferences", "Spade / melee"), "cg_padToolSpade");
            layouter.AddPadControl(_Tr("Preferences", "Block"), "cg_padToolBlock");
            layouter.AddPadControl(_Tr("Preferences", "Weapon"), "cg_padToolWeapon");
            layouter.AddPadControl(_Tr("Preferences", "Grenade"), "cg_padToolGrenade");
            layouter.AddPadControl(_Tr("Preferences", "Color previous"), "cg_padPalettePrev");
            layouter.AddPadControl(_Tr("Preferences", "Color next"), "cg_padPaletteNext");
            layouter.AddPadControl(_Tr("Preferences", "Color left"), "cg_padPaletteLeft");
            layouter.AddPadControl(_Tr("Preferences", "Color right"), "cg_padPaletteRight");
            layouter.AddPadControl(_Tr("Preferences", "Team / weapon"), "cg_padLimbo");
            layouter.AddPadControl(_Tr("Preferences", "Scoreboard"), "cg_padScoreboard");
            layouter.AddPadControl(_Tr("Preferences", "Menu"), "cg_padMenu");
            layouter.AddPadControl(_Tr("Preferences", "Show FPS"), "cg_padToggleStats");
            layouter.AddCallbackButton(_Tr("Preferences", "Controller Test"),
                                       spades::ui::EventHandler(this.OpenTest));
            layouter.FinishLayout();
        }

        void OpenTest(spades::ui::UIElement @) {
            ControllerTestView view(Manager);
            view.Bounds = Parent.Bounds;
            @view.Closed = spades::ui::EventHandler(this.CloseTest);
            @testView = view;
            Parent.Enable = false;
            Parent.AddChild(view);
        }

        void CloseTest(spades::ui::UIElement @) {
            Parent.Enable = true;
            if (testView !is null) {
                Parent.RemoveChild(testView);
                @testView = null;
            }
        }
    }
}
