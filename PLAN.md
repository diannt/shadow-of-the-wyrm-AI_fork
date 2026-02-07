# LLM Streamer Persona Integration — Implementation Plan

## Objective

Turn Shadow of the Wyrm into a self-playing stream: the player character is controlled by a local LLM (Ollama), which comments on the game, breaks the fourth wall, uses RAG-backed lore, and responds to viewer chat. A split-screen TUI side panel shows the LLM's inner monologue.

---

## Infrastructure

| Service | Address | Status |
|---------|---------|--------|
| Ollama | `http://172.29.64.1:11434` | Running — `PetrosStav/gemma3-tools:4b`, `nomic-embed-text:latest` |
| Qdrant | `http://localhost:6333` | Running in Docker |
| nlohmann/json | `/usr/include/nlohmann/json.hpp` | System-installed |
| httplib | `third_party/httplib.h` (vendored) | Header-only |

---

## Phase 1 — Build System & Dependencies

### Goals
- Add `neuro/` module and `third_party/` to the build without breaking existing configs
- Vendor `httplib.h`
- Verify CursesDebug still compiles

### Files to Create
| Path | Action |
|------|--------|
| `third_party/httplib.h` | Copy from `/home/maatru/dev/code_pref2/model_b/Third/httplib.h` |
| `neuro/include/*.hpp` | Stub headers (pragma once only) |
| `neuro/source/*.cpp` | Stub sources (include own header only) |

### Files to Modify
| Path | Change |
|------|--------|
| `premake4.lua` | Add `"neuro/include"`, `"third_party"` to `includedirs`; add `"ENABLE_NEURO"` to CursesDebug `defines` |

### Test
```bash
premake4 gmake && make config=cursesdebug 2>&1 | tail -5
# Expect: no errors
```

---

## Phase 2 — LLM Controller & Persona Skeleton

### New Files in `neuro/`

| Header | Role |
|--------|------|
| `NeuroConfig.hpp` | POD: hosts, ports, model names, system prompt path, enabled flag |
| `LLMKeyboardController.hpp/.cpp` | Extends `NullKeyboardController`; `queue<int>` + mutex + condvar |
| `MessageObserver.hpp/.cpp` | Singleton deque ring buffer (cap 50); hooked into MessageManager |
| `OllamaClient.hpp/.cpp` | HTTP POST `/api/chat` and `/api/embeddings` via httplib |
| `QdrantClient.hpp/.cpp` | HTTP POST to Qdrant REST API (ensure_collection, upsert, search) |
| `GameStateSerializer.hpp/.cpp` | JSON dump: player stats, FOV grid, recent messages, active quests |
| `LLMActionTranslator.hpp/.cpp` | JSON → `vector<int>` key codes |
| `StreamerPersona.hpp/.cpp` | Orchestrator singleton: serialize → RAG → LLM → enqueue |

### Existing File Changes

| File | Change |
|------|--------|
| `include/ClassIdentifiers.hpp` | Add `CLASS_ID_LLM_KEYBOARD_CONTROLLER = 309` |
| `controller/source/ControllerFactory.cpp` | Register LLMKeyboardController under `#ifdef ENABLE_NEURO` |
| `engine/source/MessageManager.cpp` | After buffer write in `add_new_message()`: `MessageObserver::instance().on_message(text)` under `#ifdef ENABLE_NEURO` |
| `engine/source/Game.cpp` | In `process_action_for_creature()`, after `update_display()` (line ~986): call `StreamerPersona::instance().decide(...)` under `#ifdef ENABLE_NEURO` |
| `engine/source/ShadowOfTheWyrmEngine.cpp` | Swap controller to `LLMKeyboardController` when `ENABLE_NEURO` and `neuro_enabled=1` in settings |
| `swyrm.ini` | Add `neuro_enabled=0` |

### Key Data Structures

**NeuroConfig:**
```cpp
struct NeuroConfig {
    std::string ollama_host = "172.29.64.1";
    int         ollama_port = 11434;
    std::string llm_model   = "PetrosStav/gemma3-tools:4b";
    std::string embed_model = "nomic-embed-text:latest";
    std::string qdrant_host = "localhost";
    int         qdrant_port = 6333;
    std::string collection  = "sotw_lore";
    std::string persona_file = "data/neuro_persona.txt";
    bool        enabled     = false;
};
```

**LLM JSON output (one per turn):**
```json
{"action":"move","direction":"north","thought":"Heading toward that orc I spotted."}
```

**Action → ASCII key mapping:**

| Action | Key |
|--------|-----|
| move north | `'8'` |
| move south | `'2'` |
| move east | `'6'` |
| move west | `'4'` |
| move ne | `'9'` |
| move nw | `'7'` |
| move se | `'3'` |
| move sw | `'1'` |
| up/stairs | `'<'` |
| down | `'>'` |
| search/wait | `'s'` |
| pickup | `','` |
| inventory | `'i'` |
| eat | `'e'` |
| chat NPC | `'C'` |
| cast spell | `'z'` |
| pray | `'_'` |
| rest | `'5'` |
| save | `'S'` |

### Test
Stub `StreamerPersona::decide()` enqueues `'s'` → character auto-waits every turn, no keyboard needed.

---

## Phase 3 — Full LLM Loop (I/O Integration)

### Data Flow
```
Game turn:
  update_display() → FOV computed
  StreamerPersona::decide(player, map, fov_map)
    ├─ GameStateSerializer::to_json()     → JSON context
    ├─ QdrantClient::search(embed(query)) → lore snippets
    ├─ OllamaClient::chat(messages)       → JSON response
    └─ LLMActionTranslator::translate()   → enqueue_sequence()
  PlayerDecisionStrategy::get_decision()
    └─ controller->get_char_as_int()      → pops from queue
```

### System Prompt (`data/neuro_persona.txt`)
```
You are Aldric, a human fighter trapped inside Shadow of the Wyrm.
You know you are in a video game being streamed to an audience.
Break the fourth wall. Comment on mechanics, lore, and your plight.
Each turn respond with ONLY one JSON object:
{"action":"<action>","direction":"<dir>","thought":"<30 words max>"}
Never output anything else.
```

### User Prompt Structure (per turn)
```json
{
  "turn": 42,
  "player": {"name":"Aldric","hp":"18/24","level":3},
  "visible": {"creatures":["rat at (11,16)"],"items":["sword at (9,15)"]},
  "events": ["You hit the rat for 3 damage.","You feel hungry."],
  "quests": ["Retrieve the Amulet"],
  "lore": "Rats are weak but numerous. They bite and occasionally cause disease."
}
```

### Test
```bash
./ShadowOfTheWyrm &
tail -f logs/neuro_$(date +%Y-%m-%d).log
# Expect: JSON request/response pairs; character moves on map
```

---

## Phase 4 — RAG Lore Ingestion

### New Tool: `tools/LoreIngestor.cpp`
1. Check `data/wyrm_lore_*.md` — if present, skip ingestion
2. Parse `data/ShadowOfTheWyrm_Creatures.xml` via Xerces-C → creature descriptions
3. Parse `scripts/quests/**/*.lua` via `std::regex` → quest text chunks
4. Embed each chunk via `nomic-embed-text` (768-dim)
5. Upsert to Qdrant collection `wyrm_lore_<YYYYMMDD_HHMMSS>`
6. Write manifest `data/wyrm_lore_<timestamp>.md`

### Qdrant Collection Schema
```json
{"vectors": {"size": 768, "distance": "Cosine"}}
```
Point payload: `{"text":"...","type":"creature|quest","entity_id":"..."}`.

### RAG Query in StreamerPersona
For each visible creature name: `"How do I fight the <name>?"` → embed → search top-3 → append to prompt.

### Test
Walk near a rat → verify `lore` field in Ollama prompt log contains rat description.

---

## Phase 5 — Split-Screen TUI

### Layout (requires terminal ≥120 cols wide)
```
┌──────────────────────────────────┬────────────────────┐
│                                  │  [Streamer Chat]   │
│   Game Map (cols 0-79)           │                    │
│   unchanged rendering            │  turn 42: "I see   │
│                                  │  an orc. Should I  │
│                                  │  fight or flee?"   │
│                                  │                    │
│   [Message Buffer top 2 rows]    │  [VIEWER] go north │
│   [Stats bottom 4 rows]          │                    │
└──────────────────────────────────┴────────────────────┘
```

### Changes to `display/source/CursesDisplay.cpp`
- In `create()`: if `TERMINAL_MAX_COLS >= 120`, `neuro_panel = newwin(TERMINAL_MAX_ROWS, 40, 0, 80)`
- New: `update_neuro_panel(vector<string> lines)` — clears, draws box, prints lines
- Call from `Game::process_action_for_creature()` after `persona.decide()`

### User Chat Channel
- Named pipe: `data/user_chat.fifo`
- `StreamerPersona` polls non-blocking each turn; appends `[VIEWER]` messages to LLM history

### Test
```bash
# In tmux, resize to 120 cols then run game
# In another pane: echo "go find the stairs" > data/user_chat.fifo
```

---

## Deliverable Checklist

- [ ] **Phase 1**: CursesDebug compiles with ENABLE_NEURO
- [ ] **Phase 2**: Character auto-waits (stub), no keyboard needed
- [ ] **Phase 3**: LLM drives character — moves, searches, fights
- [ ] **Phase 3**: All game messages feed LLM context
- [ ] **Phase 3**: Quest state exposed to LLM
- [ ] **Phase 4**: Lore ingested to Qdrant; creature lore in prompts
- [ ] **Phase 5**: Split-screen panel with LLM thoughts
- [ ] **Phase 5**: User chat influences LLM decisions
- [ ] Screenshots at each phase milestone
- [ ] CLAUDE.md + PLAN.md committed

---

## Risk Mitigations

| Risk | Fix |
|------|-----|
| LLM bad JSON | `nlohmann::json::parse` in try/catch; fallback `'s'` |
| Ollama down/slow | httplib timeouts (5s connect, 30s read); fallback |
| Confirmation prompts | Detect "Really" in recent messages; enqueue `'y'` |
| Save corruption from new ClassId | LLMKeyboardController serialize = no-op |
| Terminal narrow | Skip panel creation if cols < 120 |
| httplib ODR | Include `httplib.h` ONLY in `OllamaClient.cpp` |

---

## Progress Log

| Date | Phase | Status | Notes |
|------|-------|--------|-------|
| 2026-02-06 | Planning | Done | CLAUDE.md + PLAN.md committed |
