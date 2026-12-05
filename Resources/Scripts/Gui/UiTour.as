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

    class HandheldTourState {
        int phase = 0;
        int hold = 0;
        bool exitRequested = false;

        void Advance(string shot) {
            if (exitRequested)
                return;
            hold++;
            if (hold < 2)
                return;
            hold = 0;
            if (shot.length > 0)
                RequestUiShot(shot);
            phase++;
        }

        void FinishAfter(int lastPhase) {
            if (phase > lastPhase and not exitRequested) {
                exitRequested = true;
                RequestUiTourExit();
            }
        }
    }

    HandheldTourState @TourOfMain(MainScreenUI @ui) {
        if (ui.tour is null)
            @ui.tour = HandheldTourState();
        return ui.tour;
    }

    HandheldTourState @TourOfStartup(StartupScreenUI @ui) {
        if (ui.tour is null)
            @ui.tour = HandheldTourState();
        return ui.tour;
    }

    void HandheldTourMainBegin(MainScreenUI @ui) {
        HandheldTourState @tour = TourOfMain(ui);
        if (tour.phase == 0)
            ui.mainMenu.TourFocusConnect();
        else if (tour.phase == 1)
            ui.mainMenu.TourFocusServerRow();
        else if (tour.phase == 2)
            ui.mainMenu.TourOpenSetup();
        else if (tour.phase == 3)
            ui.mainMenu.TourSetupControls();
        else if (tour.phase == 4)
            ui.mainMenu.TourSetupController();
    }

    void HandheldTourMainEnd(MainScreenUI @ui) {
        HandheldTourState @tour = TourOfMain(ui);
        if (tour.phase == 0)
            tour.Advance("main-menu");
        else if (tour.phase == 1)
            tour.Advance("server-browser");
        else if (tour.phase == 2)
            tour.Advance("setup-game");
        else if (tour.phase == 3)
            tour.Advance("setup-controls");
        else if (tour.phase == 4)
            tour.Advance("setup-controller");
        tour.FinishAfter(4);
    }

    void HandheldTourMainLate(MainScreenUI @ui) {
        if (TourOfMain(ui).exitRequested)
            UiTourComplete();
    }

    void HandheldTourStartupBegin(StartupScreenUI @ui) {
        HandheldTourState @tour = TourOfStartup(ui);
        if (tour.phase == 0)
            ui.mainMenu.TourFocusGraphics();
        else if (tour.phase == 1)
            ui.mainMenu.TourFocusAudio();
    }

    void HandheldTourStartupEnd(StartupScreenUI @ui) {
        HandheldTourState @tour = TourOfStartup(ui);
        if (tour.phase == 0)
            tour.Advance("startup-graphics");
        else if (tour.phase == 1)
            tour.Advance("startup-audio");
        tour.FinishAfter(1);
    }

    void HandheldTourStartupLate(StartupScreenUI @ui) {
        if (TourOfStartup(ui).exitRequested)
            UiTourComplete();
    }

}
