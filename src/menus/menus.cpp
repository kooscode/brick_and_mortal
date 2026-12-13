// The title screen's menus: XODK UI's widgets (menu, panels, form, on-screen keyboard, lists, badges, dialogs, hints)
// skinned with a theme in the title's look, drawn over its OpenGL scene (ui::OpenOverlay). Input is the title's: it
// passes each frame's presses in.

#include "menus/menus.hpp"

#include "console/console.hpp"
#include "maths/maths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace brick_and_mortal {

namespace {

namespace ui = xodk::ui;
using xodk::input::gamepad::Button;

enum class MenuScreen : uint8_t {
    ATTRACT,  // the name and PRESS START over the scene, nothing else
    MAIN,
    NEW_RUN,
    LOAD,
    RUN,
};

// What the menus keep between frames.
struct Menus {
    MenuScreen screen = MenuScreen::ATTRACT;
    std::string records;   // the best run, for the attract screen's frame
    std::vector<Run> runs;
    bool touched = false;  // a press since the first menu opened
    // The first menu.
    ui::MenuState main;
    // A new run: its name, typed on the keyboard, and its difficulty; the focus on the form or on START.
    ui::TextBoxState name{"", 0, RUN_NAME_CHARACTERS};
    std::string nameBefore;
    ui::KeyboardState keyboard;
    bool typing = false;
    int difficulty = static_cast<int>(Difficulty::NORMAL);
    ui::FormState form;
    bool onStart = false;
    // The saved runs, and the one opened: its rows (CONTINUE, then each floor reached).
    ui::ListState runList;
    int runSelected = 0;
    ui::ListState floorList;
    int floorSelected = 0;
    std::vector<int> floors;  // the rows' floors; the first row is CONTINUE, on the run's latest floor
    // Deleting a run: the question up.
    bool asking = false;
    ui::Dialog question;
    ui::Toast toast;
    // The pause menu, and its question before abandoning a run.
    ui::MenuState pause;
    bool pauseAsking = false;
    ui::Dialog pauseQuestion;
};
Menus menus;

const ui::Theme &MenuTheme()
{
    static const ui::Theme theme = [] {
        // The title's own colours: amber light on dark, smoky stone glass.
        ui::Theme made = ui::PlainTheme();
        made.accent = ui::MakeColour(0xE0A040);
        made.accentLight = ui::MakeColour(0xFFD890);
        made.accentPale = ui::MakeColour(0xFFF2D8);
        made.accentDark = ui::MakeColour(0x7A4A12);
        made.accentDeep = ui::MakeColour(0x2A1806);
        made.textOnAccent = ui::MakeColour(0x1A0E04);
        made.text = ui::MakeColour(0xE8E0D0);
        made.dimText = ui::MakeColour(0x9A9080);
        // Questions and warnings in the same fire: amber, and an ember red rather than a stock red.
        made.warning = ui::MakeColour(0xE8B048);
        made.error = ui::MakeColour(0xD0582C);
        made.metal = ui::MakeColour(0x6A6054);
        made.panelTop = ui::MakeColour(0x241E1A, 0.86f);
        made.panelBottom = ui::MakeColour(0x100C0A, 0.92f);
        made.plateTop = ui::MakeColour(0x3A3028, 0.9f);
        made.plateBottom = ui::MakeColour(0x1E1814, 0.9f);
        made.track = ui::MakeColour(0x2A221C, 0.8f);
        made.headingPlate = ui::MakeColour(0x3A2A18, 0.9f);
        made.font = ui::Font::MODERN_DOS_8X16;
        made.capitals = true;
        made.background = ui::Background::NONE;
        made.darkSides = true;
        made.glow = 0.8f;
        return made;
    }();
    return theme;
}

uint32_t NextPlayed()
{
    uint32_t highest = 0;
    for (const Run &run : menus.runs)
        highest = std::max(highest, run.played);
    return highest + 1;
}

bool IsDirectionUp(Button button)
{
    return button == Button::DPAD_UP || button == Button::LEFT_STICK_UP;
}

bool IsDirectionDown(Button button)
{
    return button == Button::DPAD_DOWN || button == Button::LEFT_STICK_DOWN;
}

// A list's selection moved by up and down (held directions stop at the ends); true when the press was one of them.
bool StepList(int &selected, int count, const MenuPress &press)
{
    int step = IsDirectionUp(press.button) ? -1 : (IsDirectionDown(press.button) ? 1 : 0);
    if (step == 0 || count <= 0)
        return false;
    int next = selected + step;
    if (press.repeat)
        next = std::clamp(next, 0, count - 1);
    else
        next = (next + count) % count;
    selected = next;
    return true;
}

void OpenRun(int index)
{
    const Run &run = menus.runs[static_cast<size_t>(index)];
    menus.floors.clear();
    menus.floors.push_back(run.latestFloor);
    for (int floor = 1; floor <= FLOOR_COUNT; floor++) {
        if (run.checkpoints[floor].reached)
            menus.floors.push_back(floor);
    }
    menus.floorSelected = 0;
    menus.floorList = {};
    menus.screen = MenuScreen::RUN;
}

// A floor's row: "FLOOR 3 - THE DROWNED LIBRARY" (BOSS is drawn beside a boss's floor).
std::string DescribeFloor(int floor)
{
    char text[64];
    std::snprintf(text, sizeof(text), "FLOOR %d - %s", floor, ThemeOf(floor).name);
    return text;
}

// --- Answering presses

MenuChoice PressMain(const MenuPress &press)
{
    MenuChoice choice;
    bool hasRuns = !menus.runs.empty();
    int count = hasRuns ? 3 : 1;
    ui::MenuResult result = ui::PressMenu(menus.main, count, press.button, press.repeat);
    if (result == ui::MenuResult::CANCELLED) {
        menus.screen = MenuScreen::ATTRACT;
        return choice;
    }
    if (result != ui::MenuResult::CHOSEN && press.button != Button::START)
        return choice;
    int item = hasRuns ? menus.main.selected : 1;
    if (item == 0) {
        const Run &run = menus.runs.front();
        choice.start = true;
        choice.run = run;
        choice.floor = run.latestFloor;
        Log("brick_and_mortal: menu continue \"%s\" floor %d\n", run.name.c_str(), run.latestFloor);
    } else if (item == 1) {
        menus.screen = MenuScreen::NEW_RUN;
        menus.name.text.clear();
        menus.name.caret = 0;
        menus.difficulty = static_cast<int>(Difficulty::NORMAL);
        menus.form = {};
        menus.onStart = false;
        menus.typing = false;
        Log("brick_and_mortal: menu new run\n");
    } else {
        menus.screen = MenuScreen::LOAD;
        menus.runSelected = 0;
        menus.runList = {};
        Log("brick_and_mortal: menu load\n");
    }
    return choice;
}

MenuChoice PressNewRun(const MenuPress &press, std::span<const ui::Field> fields)
{
    MenuChoice choice;
    if (menus.typing) {
        ui::KeyboardResult result = ui::PressKeyboard(menus.keyboard, menus.name, press.button);
        if (result == ui::KeyboardResult::ENTER)
            menus.typing = false;
        if (result == ui::KeyboardResult::CANCEL) {
            menus.name.text = menus.nameBefore;
            menus.name.caret = menus.name.text.size();
            menus.typing = false;
        }
        return choice;
    }
    if (press.button == Button::B) {
        menus.screen = MenuScreen::MAIN;
        return choice;
    }
    if (menus.onStart) {
        if (IsDirectionUp(press.button)) {
            menus.onStart = false;
        } else if (press.button == Button::A || press.button == Button::START) {
            Run run;
            run.name = MakeRunName(menus.name.text, menus.runs);
            run.difficulty = static_cast<Difficulty>(menus.difficulty);
            run.played = NextPlayed();
            run.checkpoints[1].reached = true;
            if (!WriteRun(run)) {
                ui::ShowToast(menus.toast, "THE RUN COULD NOT BE SAVED");
                return choice;
            }
            choice.start = true;
            choice.run = run;
            choice.floor = 1;
            Log("brick_and_mortal: menu start \"%s\" %s\n", run.name.c_str(), DescribeDifficulty(run.difficulty));
        }
        return choice;
    }
    ui::FormPress result = ui::PressForm(fields, menus.form, press.button);
    if (result.result == ui::FormResult::ACTIVATED && result.field == 0) {
        menus.nameBefore = menus.name.text;
        ui::OpenKeyboard(menus.keyboard, ui::KeyboardLayout::TEXT, menus.name.text.empty());
        menus.typing = true;
    } else if (result.result == ui::FormResult::PAST_END || (press.button == Button::START)) {
        menus.onStart = true;
    }
    return choice;
}

MenuChoice PressLoad(const MenuPress &press)
{
    MenuChoice choice;
    int count = static_cast<int>(menus.runs.size());
    if (menus.asking) {
        ui::DialogAnswer answer = ui::PressDialog(menus.question, press.button);
        if (answer == ui::DialogAnswer::CONFIRM && menus.runSelected < count) {
            if (DeleteRun(menus.runs[static_cast<size_t>(menus.runSelected)].name)) {
                menus.runs = LoadRuns();
                menus.runSelected = std::clamp(menus.runSelected, 0, std::max(0, static_cast<int>(menus.runs.size()) - 1));
                ui::ShowToast(menus.toast, "RUN DELETED");
            } else {
                ui::ShowToast(menus.toast, "THE RUN COULD NOT BE DELETED");
            }
        }
        if (answer != ui::DialogAnswer::NONE)
            menus.asking = false;
        return choice;
    }
    if (press.button == Button::B) {
        menus.screen = MenuScreen::MAIN;
        return choice;
    }
    if (count == 0 || StepList(menus.runSelected, count, press))
        return choice;
    if (press.button == Button::A) {
        OpenRun(menus.runSelected);
    } else if (press.button == Button::X) {
        menus.question = ui::Dialog{};
        menus.question.kind = ui::DialogKind::WARNING;
        menus.question.title = "DELETE THIS RUN?";
        menus.question.detail = menus.runs[static_cast<size_t>(menus.runSelected)].name;
        menus.question.alert = "ITS CHECKPOINTS ARE LOST FOR GOOD";
        menus.question.confirm = "DELETE";
        menus.question.cancel = "KEEP";
        menus.asking = true;
    }
    return choice;
}

MenuChoice PressRun(const MenuPress &press)
{
    MenuChoice choice;
    if (press.button == Button::B) {
        menus.screen = MenuScreen::LOAD;
        return choice;
    }
    if (StepList(menus.floorSelected, static_cast<int>(menus.floors.size()), press))
        return choice;
    if (press.button == Button::A || press.button == Button::START) {
        Run run = menus.runs[static_cast<size_t>(menus.runSelected)];
        run.played = NextPlayed();
        choice.start = true;
        choice.run = run;
        choice.floor = menus.floors[static_cast<size_t>(menus.floorSelected)];
        Log("brick_and_mortal: menu play \"%s\" floor %d\n", run.name.c_str(), choice.floor);
    }
    return choice;
}

// --- Drawing

// A panel in the middle of the screen, under the title's name, with a heading; its inside.
ui::Rect DrawScreenPanel(const char *heading)
{
    ui::Rect screen = ui::GetScreenArea();
    float width = std::min(560.0f, screen.w - 40.0f);
    ui::Rect area{screen.x + (screen.w - width) * 0.5f, screen.y + 160.0f, width, screen.h - 205.0f};
    ui::Panel panel = ui::DrawPanel(area, 14);
    ui::DrawHeading(panel.x, panel.y, panel.width, heading);
    return ui::Rect{panel.x, panel.y + 30.0f, panel.width, panel.bottom - panel.y - 30.0f};
}

void DrawLegend(std::initializer_list<ui::Hint> hints)
{
    ui::Rect screen = ui::GetScreenArea();
    float width = ui::MeasureHints(hints);
    ui::DrawHints(screen.x + (screen.w - width) * 0.5f, screen.y + screen.h - 30.0f, hints);
}

void DrawAttract()
{
    const ui::Theme &theme = MenuTheme();
    ui::Rect screen = ui::GetScreenArea();
    float centre = screen.x + screen.w * 0.5f;
    if (std::fmod(ui::GetTime(), 1.2f) < 0.85f)
        ui::DrawCentredText(centre, screen.y + 300.0f, "PRESS START", theme.accentPale, 2);
    if (menus.records.empty())
        return;
    float width = 8.0f * static_cast<float>(menus.records.size()) + 40.0f;
    ui::Rect frame{centre - width * 0.5f, screen.y + screen.h - 46.0f, width, 30.0f};
    ui::DrawPanel(frame, 6);
    ui::DrawCentredText(centre, ui::CentreIn(frame, ui::GetTextHeight()), menus.records, theme.accentLight);
}

// One control's row: its button as the pad shows it, and what it does.
void DrawControl(float x, float y, const ui::ButtonGlyph &glyph, const char *action)
{
    const ui::Theme &theme = MenuTheme();
    float glyphWidth = ui::DrawButtonGlyph(x, y, glyph, 20);
    static_cast<void>(glyphWidth);
    ui::DrawText(x + 92.0f, y + 6.0f, action, theme.text);
}

void DrawMain()
{
    const ui::Theme &theme = MenuTheme();
    ui::Rect screen = ui::GetScreenArea();
    float top = screen.y + 160.0f;
    float height = screen.h - 210.0f;
    float gap = 16.0f;
    float width = std::min(360.0f, (screen.w - 60.0f - gap) * 0.5f);
    float left = screen.x + (screen.w - width * 2.0f - gap) * 0.5f;

    // PLAY: the menu, and what CONTINUE goes on with.
    ui::Panel play = ui::DrawPanel(ui::Rect{left, top, width, height}, 14);
    ui::DrawHeading(play.x, play.y, play.width, "PLAY");
    ui::Rect area{play.x + 16.0f, play.y + 34.0f, play.width - 32.0f, 118.0f};
    if (menus.runs.empty()) {
        ui::DrawMenu(ui::Rect{area.x, area.y, area.w, 40.0f}, {"NEW RUN"}, menus.main, 34);
    } else {
        ui::DrawMenu(area, {"CONTINUE", "NEW RUN", "LOAD RUN"}, menus.main, 34);
        // What CONTINUE goes on with, set apart under a heading of its own.
        const Run &run = menus.runs.front();
        float y = area.y + area.h + 30.0f;
        ui::DrawHeading(play.x, y, play.width, "LAST PLAYED");
        float centre = play.x + play.width * 0.5f;
        {
            ui::AsWrittenScope asWritten;
            ui::DrawCentredText(centre, y + 30.0f, run.name, theme.accentLight);
        }
        char detail[96];
        std::snprintf(detail, sizeof(detail), "%s - %s", DescribeFloor(run.latestFloor).c_str(), DescribeDifficulty(run.difficulty));
        ui::DrawCentredText(centre, y + 48.0f, detail, theme.dimText);
    }

    // CONTROLS: each button as the pad shows it.
    ui::Panel controls = ui::DrawPanel(ui::Rect{left + width + gap, top, width, height}, 14);
    ui::DrawHeading(controls.x, controls.y, controls.width, "CONTROLS");
    struct Control {
        ui::ButtonGlyph glyph;
        const char *action;
    };
    const Control rows[] = {
        {ui::PillGlyph("L STICK"), "MOVE"},
        {ui::GamepadGlyph(Button::A), "SWORD (HOLD: COMBO)"},
        {ui::GamepadGlyph(Button::B), "ROLL"},
        {ui::GamepadGlyph(Button::X), "BOW"},
        {ui::GamepadGlyph(Button::Y), "POTION"},
        {ui::GamepadGlyph(Button::RIGHT_TRIGGER), "EMBER BURST"},
        {ui::GamepadGlyph(Button::START), "PAUSE"},
    };
    float y = controls.y + 36.0f;
    for (const Control &row : rows) {
        DrawControl(controls.x + 16.0f, y, row.glyph, row.action);
        y += 30.0f;
    }
    DrawLegend({{ui::GamepadGlyph(Button::A), "SELECT"}, {ui::GamepadGlyph(Button::B), "BACK"}});
}

void DrawNewRun(std::span<const ui::Field> fields)
{
    const ui::Theme &theme = MenuTheme();
    ui::Rect inside = DrawScreenPanel("NEW RUN");
    ui::Stack rows(inside, 6);
    ui::Rect formArea = rows.Row(80);
    ui::DrawForm(formArea, fields, menus.form, 36, !menus.onStart && !menus.typing);
    ui::Rect effect = rows.Row(20);
    ui::DrawCentredText(effect.x + effect.w * 0.5f, effect.y + 2.0f, DescribeDifficultyEffect(static_cast<Difficulty>(menus.difficulty)), theme.dimText);
    rows.Space(6);
    ui::Rect startRow = rows.Row(40);
    ui::Rect start{startRow.x + startRow.w * 0.5f - 110.0f, startRow.y, 220.0f, 40.0f};
    ui::DrawBoxButton(start, "START", menus.onStart, {.shine = true});
    ui::Rect note = rows.Row(20);
    ui::DrawCentredText(note.x + note.w * 0.5f, note.y + 2.0f, "THE DIFFICULTY STAYS WITH THE RUN", theme.dimText);
    if (menus.typing) {
        ui::Rect screen = ui::GetScreenArea();
        ui::DrawKeyboard(ui::PlaceKeyboard(menus.keyboard, screen, formArea.y + 44.0f), menus.keyboard);
        return;
    }
    DrawLegend({{ui::GamepadGlyph(Button::A), "SELECT"}, {ui::ArrowGlyph(ui::ButtonShape::LEFT_RIGHT), "DIFFICULTY"}, {ui::GamepadGlyph(Button::B), "BACK"}});
}

void DrawLoad()
{
    const ui::Theme &theme = MenuTheme();
    ui::Rect inside = DrawScreenPanel("LOAD RUN");
    int count = static_cast<int>(menus.runs.size());
    if (count == 0) {
        ui::DrawCentredText(inside.x + inside.w * 0.5f, inside.y + 40.0f, "NO SAVED RUNS", theme.dimText);
    } else {
        ui::ListView list = ui::BeginList(inside, count, 30, menus.runSelected, menus.runList);
        for (int index = 0; index < count; index++) {
            if (!ui::IsRowVisible(list, index))
                continue;
            const Run &run = menus.runs[static_cast<size_t>(index)];
            ui::Rect row = ui::ListRow(list, index);
            bool selected = index == menus.runSelected;
            float y = ui::CentreIn(row, ui::GetTextHeight());
            {
                ui::AsWrittenScope asWritten;
                ui::DrawText(row.x + 12.0f, y, run.name, selected ? theme.accentPale : theme.text);
            }
            float x = row.x + 12.0f + 8.0f * static_cast<float>(RUN_NAME_CHARACTERS + 1);
            x += ui::DrawBadge(x, ui::CentreIn(row, 16.0f), DescribeDifficulty(run.difficulty),
                               run.difficulty == Difficulty::LEGENDARY ? theme.error : theme.accent) + 10.0f;
            char progress[32];
            if (run.won)
                std::snprintf(progress, sizeof(progress), "WON");
            else
                std::snprintf(progress, sizeof(progress), "FLOOR %d", run.latestFloor);
            ui::DrawText(row.x + row.w - 12.0f - 8.0f * static_cast<float>(std::strlen(progress)), y, progress, run.won ? theme.accentLight : theme.dimText);
        }
        ui::EndList(list);
    }
    if (menus.asking) {
        ui::DrawDialog(ui::GetScreenArea(), menus.question);
        return;
    }
    if (count == 0)
        DrawLegend({{ui::GamepadGlyph(Button::B), "BACK"}});
    else
        DrawLegend({{ui::GamepadGlyph(Button::A), "OPEN"}, {ui::GamepadGlyph(Button::X), "DELETE"}, {ui::GamepadGlyph(Button::B), "BACK"}});
}

void DrawRun()
{
    const ui::Theme &theme = MenuTheme();
    const Run &run = menus.runs[static_cast<size_t>(menus.runSelected)];
    ui::Rect inside = DrawScreenPanel(DescribeDifficulty(run.difficulty));
    {
        ui::AsWrittenScope asWritten;
        ui::DrawCentredText(inside.x + inside.w * 0.5f, inside.y, run.name, theme.accentLight, 2);
    }
    ui::Rect area{inside.x, inside.y + 36.0f, inside.w, inside.h - 36.0f};
    int count = static_cast<int>(menus.floors.size());
    ui::ListView list = ui::BeginList(area, count, 28, menus.floorSelected, menus.floorList);
    for (int index = 0; index < count; index++) {
        if (!ui::IsRowVisible(list, index))
            continue;
        ui::Rect row = ui::ListRow(list, index);
        int floor = menus.floors[static_cast<size_t>(index)];
        bool selected = index == menus.floorSelected;
        float y = ui::CentreIn(row, ui::GetTextHeight());
        std::string label = index == 0 ? "CONTINUE: " + DescribeFloor(floor) : DescribeFloor(floor);
        ui::DrawText(row.x + 12.0f, y, label, selected ? theme.accentPale : (index == 0 ? theme.accentLight : theme.text));
        if (IsBossFloor(floor))
            ui::DrawBadge(row.x + row.w - 12.0f - ui::MeasureBadge("BOSS"), ui::CentreIn(row, 16.0f), "BOSS", theme.error);
    }
    ui::EndList(list);
    DrawLegend({{ui::GamepadGlyph(Button::A), "PLAY"}, {ui::GamepadGlyph(Button::B), "BACK"}});
}

}  // namespace

bool InitializeMenus()
{
    return ui::OpenOverlay(MenuTheme());
}

void ResetMenus(const std::string &records)
{
    menus.records = records;
    menus.screen = MenuScreen::ATTRACT;
    menus.runs = LoadRuns();
    menus.main.selected = 0;
    menus.touched = false;
    menus.asking = false;
    menus.typing = false;
}

MenuChoice UpdateMenus(std::span<const MenuPress> presses)
{
    std::vector<ui::Field> fields{
        ui::Field{.kind = ui::FieldKind::TEXT, .label = "NAME", .text = &menus.name},
        ui::Field{.kind = ui::FieldKind::CHOICE, .label = "DIFFICULTY", .value = &menus.difficulty, .choices = {"EASY", "NORMAL", "HEROIC", "LEGENDARY"}},
    };
    MenuChoice choice;
    for (const MenuPress &press : presses) {
        menus.touched = true;
        switch (menus.screen) {
        case MenuScreen::ATTRACT:
            if (press.button == Button::START || press.button == Button::A) {
                menus.screen = MenuScreen::MAIN;
                menus.main.selected = 0;
                Log("brick_and_mortal: menu open\n");
            }
            break;
        case MenuScreen::MAIN:
            choice = PressMain(press);
            break;
        case MenuScreen::NEW_RUN:
            choice = PressNewRun(press, fields);
            break;
        case MenuScreen::LOAD:
            choice = PressLoad(press);
            break;
        case MenuScreen::RUN:
            choice = PressRun(press);
            break;
        }
        if (choice.start)
            break;
    }
    ui::BeginFrame();
    switch (menus.screen) {
    case MenuScreen::ATTRACT:
        DrawAttract();
        break;
    case MenuScreen::MAIN:
        DrawMain();
        break;
    case MenuScreen::NEW_RUN:
        DrawNewRun(fields);
        break;
    case MenuScreen::LOAD:
        DrawLoad();
        break;
    case MenuScreen::RUN:
        DrawRun();
        break;
    }
    ui::Rect screen = ui::GetScreenArea();
    ui::DrawToast(menus.toast, screen.x + screen.w * 0.5f, screen.y + 120.0f);
    ui::EndFrame();
    return choice;
}

bool AreMenusIdle()
{
    return menus.screen == MenuScreen::ATTRACT && !menus.touched;
}

void OpenPauseMenu()
{
    menus.pause.selected = 0;
    menus.pauseAsking = false;
}

PauseChoice UpdatePauseMenu(std::span<const MenuPress> presses, bool saved)
{
    PauseChoice choice = PauseChoice::NONE;
    for (const MenuPress &press : presses) {
        if (menus.pauseAsking) {
            ui::DialogAnswer answer = ui::PressDialog(menus.pauseQuestion, press.button);
            if (answer == ui::DialogAnswer::CONFIRM)
                choice = PauseChoice::ABANDON;
            if (answer != ui::DialogAnswer::NONE)
                menus.pauseAsking = false;
            continue;
        }
        if (press.button == Button::START || press.button == Button::B) {
            choice = PauseChoice::RESUME;
            continue;
        }
        if (ui::PressMenu(menus.pause, 2, press.button, press.repeat) != ui::MenuResult::CHOSEN)
            continue;
        if (menus.pause.selected == 0) {
            choice = PauseChoice::RESUME;
        } else {
            menus.pauseQuestion = ui::Dialog{};
            menus.pauseQuestion.kind = ui::DialogKind::QUESTION;
            menus.pauseQuestion.title = "ABANDON THIS RUN?";
            menus.pauseQuestion.detail = saved ? "YOUR LAST CHECKPOINT STAYS SAVED" : "THIS RUN IS NOT SAVED";
            menus.pauseQuestion.alert = "THIS FLOOR'S PROGRESS IS LOST";
            menus.pauseQuestion.confirm = "ABANDON";
            menus.pauseQuestion.cancel = "STAY";
            menus.pauseAsking = true;
        }
    }
    ui::BeginFrame();
    ui::Rect screen = ui::GetScreenArea();
    float width = 340.0f;
    ui::Rect area{screen.x + (screen.w - width) * 0.5f, screen.y + 140.0f, width, 196.0f};
    ui::Panel panel = ui::DrawPanel(area, 14);
    ui::DrawHeading(panel.x, panel.y, panel.width, "PAUSED");
    ui::DrawMenu(ui::Rect{panel.x + 16.0f, panel.y + 40.0f, panel.width - 32.0f, 96.0f}, {"CONTINUE", "ABANDON RUN"}, menus.pause, 36);
    // The legend inside the panel: the HUD's own lines fill the screen's bottom.
    const std::initializer_list<ui::Hint> hints{{ui::GamepadGlyph(Button::A), "SELECT"}, {ui::GamepadGlyph(Button::B), "RESUME"}};
    ui::DrawHints(panel.x + (panel.width - ui::MeasureHints(hints)) * 0.5f, area.y + area.h - 34.0f, hints);
    if (menus.pauseAsking)
        ui::DrawDialog(screen, menus.pauseQuestion);
    ui::EndFrame();
    return choice;
}

}  // namespace brick_and_mortal
