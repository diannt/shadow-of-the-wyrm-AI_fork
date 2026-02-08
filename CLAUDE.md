# Shadow of the Wyrm — Codebase Reference for AI Assistants

## Project Overview

**Shadow of the Wyrm** is a traditional roguelike written in C++17 (~88K lines, 2,878 source files). It uses:
- **ncurses** (terminal/TUI) or **SDL2** (graphical) for rendering — selectable at compile time
- **Lua 5.1** for quest scripting and creature behavior
- **Xerces-C** for XML data loading
- **Boost** (filesystem, datetime, thread, regex)
- **premake4** build system generating Unix Makefiles or Visual Studio projects

The game is single-player, turn-based, with procedural world generation. No networking existed before the LLM integration work.

---

## Directory Structure

```
/
├── source/                   Entry point (main), engine bootstrap
├── engine/                   Core game logic (26 subdirectories)
│   ├── actions/              50+ action types (move, attack, cast, etc.)
│   ├── calculators/          Damage, FOV, pathfinding math
│   ├── commands/             CommandFactory, KeyboardCommandMap, CommandProcessor
│   ├── decision_strategies/  AI behaviour (Player, Mobile, Immobile, Automatic)
│   ├── effects/              Status effects (poison, blindness, etc.)
│   ├── generators/           Procedural world/dungeon/settlement generation
│   ├── include/              Game.hpp, MessageManager.hpp, etc.
│   ├── scripting/            Lua integration (ScriptEngine, LuaAPIFunctions)
│   ├── serialization/        Save/load via binary streams
│   ├── source/               Game.cpp, ShadowOfTheWyrmEngine.cpp, etc.
│   └── translators/          Map → DisplayMap conversion
├── controller/               Input abstraction (Curses, SDL, Null)
├── display/                  Rendering (CursesDisplay, SDLDisplay)
├── world/                    Data structures (Creature, Map, Quests, Items)
├── data/                     XML game data (creatures, items, main config)
├── scripts/                  Lua quest/behavior scripts (236 files)
├── neuro/                    LLM integration (NEW — see PLAN.md)
│   ├── include/
│   └── source/
├── third_party/              Vendored headers (httplib.h)
├── tools/                    Standalone utilities (LoreIngestor)
├── texts/                    Localisation string tables
├── assets/                   Sprites/tilesets (SDL mode only)
├── sound/                    Audio system
└── premake4.lua              Build configuration
```

---

## Key Architecture Patterns

### 1. Game Singleton (`engine/include/Game.hpp`)
Everything routes through `Game::instance()`:
- `get_display()` / `get_sound()` — output
- `get_quests_ref()` — quest state
- `get_action_manager_ref()` — 50+ action dispatchers
- `get_script_engine_ref()` — Lua interpreter

### 2. Main Game Loop (`engine/source/Game.cpp::go()`)
```
while (keep_playing) {
  while (ac.has_actions()) {        // ActionCoordinator — turn order
    creature = ac.get_next();
    process_action_for_creature();  // THE input gate
  }
}
```

### 3. Input Pipeline
```
Controller::get_char_as_int()           [blocking]
  ↓ CursesKeyboardController → getch()
  ↓ SDLKeyboardController   → SDL_WaitEvent()
  ↓ NullKeyboardController  → returns -1 (used by NPCs)
  ↓ LLMKeyboardController   → pops from queue (NEW)
  ↓
PlayerDecisionStrategy::get_decision()  [line 69]
  ↓
KeyboardCommandMap::get_command_type()
  ↓
CommandFactory::create()
  ↓
CommandProcessor::process()
  ↓
ActionManager dispatch → game action executes
```

### 4. Message System (`engine/include/MessageManager.hpp`)
- Singleton via `MessageManagerFactory::instance()`
- `add_new_message(text, colour, importance)` — all game events pass through here
- `send()` — flushes unread to display
- Messages coalesce (identical consecutive messages show "(x3)" etc.)
- **LLM hook point**: `MessageObserver::instance().on_message(text)` added after buffer write

### 5. Quest System (`world/include/Quests.hpp`)
- `Quests` object lives in `Game` singleton
- Two maps: `in_progress_quest_map`, `completed_quest_map`
- Quests keyed by `quest_id` string; text via SID references
- Lua scripts at `scripts/quests/<location>/<npc>.lua` drive quest logic

### 6. Decision Strategies (`engine/decision_strategies/`)
- `DecisionStrategy` (abstract) — holds `ControllerPtr controller`
- `PlayerDecisionStrategy` — reads from controller
- `MobileDecisionStrategy` — NPC AI with pathfinding
- `DecisionStrategySelector` — picks strategy per creature per turn

### 7. Display (`display/`)
- Abstract `Display` — `draw()`, `add_message()`, `display()` (stats)
- `CursesDisplay` — 80×25 terminal, `WINDOW*` stack via `newwin()`/`delwin()`
- Layout: rows 0-1 message buffer, rows 2-20 map, rows 21-24 stats
- **LLM panel**: rows 0-24, cols 80-119 (when terminal ≥120 wide)

---

## Build Configurations

| Config | SDL | Tests | LLM | Use |
|--------|-----|-------|-----|-----|
| `Debug` | yes | yes | no | Full graphical dev |
| `CursesDebug` | no | yes | no | Headless terminal dev |
| `Release` | yes | no | no | Distribution |
| `CursesRelease` | no | no | no | Terminal distribution |

Build commands:
```bash
premake4 gmake
make config=cursesdebug      # headless, fast compile
make config=debug             # full SDL build
```

Output binary: `bin/Debug/ShadowOfTheWyrm` or `bin/CursesDebug/ShadowOfTheWyrm`.

---

## LLM Integration Overview (see PLAN.md for full detail)

The `ENABLE_NEURO` compile flag (added to CursesDebug) activates the neuro subsystem:

1. **Controller swap**: `LLMKeyboardController` replaces `CursesKeyboardController` for the player. It owns a `std::queue<int>` populated by the LLM agent before each `get_char_as_int()` call.

2. **Persona**: `StreamerPersona` serialises world state → queries Qdrant for lore → calls Ollama → translates JSON response to key codes → enqueues them.

3. **Message observer**: `MessageObserver` ring-buffer captures every `add_new_message()` call to feed recent events to the LLM context.

4. **Split panel**: `CursesDisplay` grows a right panel (cols 80-119) showing LLM "thoughts" when terminal is wide enough.

**External services (must be running):**
- Ollama: `http://172.29.64.1:11434` — models `PetrosStav/gemma3-tools:4b`, `nomic-embed-text:latest`
- Qdrant: `http://localhost:6333` — collection `wyrm_lore_<timestamp>`

---

## Key File Quick-Reference

| What you need | File |
|---------------|------|
| Game loop | `engine/source/Game.cpp` (function `go()`, line ~610) |
| Input gate | `engine/source/Game.cpp` (`process_action_for_creature()`, line ~904) |
| Player input read | `engine/decision_strategies/source/PlayerDecisionStrategy.cpp` (line ~69) |
| Controller base | `controller/include/Controller.hpp` |
| Null controller | `controller/include/NullKeyboardController.hpp` |
| Messages | `engine/source/MessageManager.cpp` |
| Quest data | `world/include/Quests.hpp`, `world/source/Quests.cpp` |
| Main entry | `source/ShadowOfTheWyrm.cpp` |
| Engine startup | `engine/source/ShadowOfTheWyrmEngine.cpp` |
| Display layout | `display/source/DisplayConstants.cpp` |
| Curses display | `display/source/CursesDisplay.cpp` |
| Class IDs | `include/ClassIdentifiers.hpp` |
| Build config | `premake4.lua` |
| Creature XML | `data/ShadowOfTheWyrm_Creatures.xml` |
| Quest scripts | `scripts/quests/` (236 Lua files) |
| LLM config | `neuro/include/NeuroConfig.hpp`, `data/neuro_persona.txt` |
