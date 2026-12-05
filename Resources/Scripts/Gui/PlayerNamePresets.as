/*
 Copyright (c) 2026 the OpenSpades contributors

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

    // cg_playerNamePresets is a comma-separated config value. The client does not
    // ship a list of names in code. An empty value means no preset buttons.
    array<string> @SplitPlayerNamePresets(string raw) {
        array<string> @names = array<string>();
        string cur = "";
        for (uint i = 0; i <= raw.length; i++) {
            bool boundary = i == raw.length or raw[i] == uint8(44);
            if (not boundary) {
                cur += raw.substr(i, 1);
                continue;
            }
            int begin = 0;
            int end = int(cur.length);
            while (begin < end and(cur[begin] == uint8(32) or cur[begin] == uint8(9)))
                begin++;
            while (end > begin and(cur[end - 1] == uint8(32) or cur[end - 1] == uint8(9)))
                end--;
            if (end > begin) {
                string name = cur.substr(uint(begin), uint(end - begin));
                if (name.length > 15)
                    name = name.substr(0, 15);
                names.insertLast(name);
            }
            cur = "";
        }
        return names;
    }

    funcdef void PlayerNameChosen(string name);

    class PlayerNamePresetButton : spades::ui::Button {
        string preset;
        PlayerNameChosen @chosen;
        PlayerNamePresetButton(spades::ui::UIManager @manager, string preset) {
            super(manager);
            this.preset = preset;
            Caption = preset;
        }
        void OnActivated() {
            if (chosen !is null)
                chosen(preset);
            Button::OnActivated();
        }
    }
}
