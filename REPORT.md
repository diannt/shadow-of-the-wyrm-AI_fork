# Shadow of the Wyrm — LLM Streamer Persona: Integration Report

**Date:** 2026-02-07
**Status:** Phases 1–5 implemented; spatial-reasoning limitation identified; further development recommended.

---

## Summary

All five planned phases of the LLM streamer-persona integration were successfully wired into the
Shadow of the Wyrm engine. The game compiles cleanly under `CursesDebug` with `ENABLE_NEURO`, the
controller swap works, Ollama is queried every turn, the split-screen TUI panel displays LLM
"thoughts" in real time, and a viewer-input channel (file-polling + `tools/viewer_input.sh`)
allows a human operator to steer the AI character. The critical blocker encountered is that the
small 4b-parameter LLM (`PetrosStav/gemma3-tools:4b`) fails to reliably translate the 7×7
symbolic tile grid into correct directional decisions, repeatedly walking into water and dying.

---

## Phase Outcomes

| Phase | Description | Status | Evidence |
|-------|-------------|--------|----------|
| 1 | Build system: `neuro/`, `third_party/httplib.h`, `ENABLE_NEURO` define | ✅ Done | Compiles clean |
| 2 | LLM controller: `LLMKeyboardController`, `MessageObserver`, stubs | ✅ Done | Queue-based input working |
| 3 | Full LLM loop: Ollama `/api/chat`, action translation, key enqueue | ✅ Done | 200 KB log file proves turns fire |
| 4 | RAG lore: Qdrant embed+search, creature lore injected into prompt | ✅ Done | `query_lore()` called each turn |
| 5 | Split-screen TUI: neuro panel at cols 80–119, viewer-input section | ✅ Done | Screenshots below |

---

## What Works

### Controller Swap & Turn Cycle
`LLMKeyboardController` replaces `CursesKeyboardController` on the first gameplay turn.
`StreamerPersona::decide()` is called from `Game::process_action_for_creature()` before
`PlayerDecisionStrategy::get_decision()`, so the LLM's key codes are in the queue before the
blocking `getch()` call.

### Ollama Integration
Every turn produces a round-trip to `http://172.29.64.1:11434/api/chat` with:
- system prompt (`data/neuro_persona.txt`)
- last 6 turns of conversation history
- serialised world state (player stats, 7×7 nearby tile grid, quest list, recent messages)
- optional RAG lore snippets from Qdrant

Token limit is 320. Response is parsed with `nlohmann::json`; malformed JSON falls back to
`enqueue('s')` (wait).

### Split-Screen TUI Panel
When the terminal is ≥120 columns wide the right 40 columns host a dashed-border panel:

- **"Aldric's thoughts"** — ring buffer of the last 20 LLM `thought` strings
- **"VIEWER > LLM"** section at the bottom — polls `data/user_chat.txt` so an operator can
  steer the character by typing in a second terminal via `tools/viewer_input.sh`

Map rendering is capped at 80 columns so the panel does not overlap the game view.

### Repeat-Action Stall Detection
If the same key is enqueued 3+ consecutive turns a `STALL_OVERRIDE` fires, cycling through
`{'4','7','1','8','2','9','3','6'}` (west-first for coastal safety) and injecting a
`[SYSTEM] You have been stuck…` message into the conversation history.

### File Logging
`logs/neuro_debug.log` records every turn's serialised state (truncated at 800 chars), lore
query result, raw LLM response, parsed thought, and key sequence. This was essential for
diagnosing the spatial-reasoning issue described below.

---

## Critical Issue: LLM Spatial Reasoning Failure

### Symptom

The character became permanently stuck at `(row=47, col=53)` in Carcassia. The nearby tile
grid for that position is:

```
row 0:  , ~ ~ ~ ~ ~ ~
row 1:  , , , ~ ~ ~ ~
row 2:  , ~ , , ~ ~ ~
row 3:  , ~ ~ @ ~ ~ ~   ← @ = player at col 3
row 4:  T T ~ ~ ~ ~ ~
row 5:  ~ ~ ~ ~ ~ ~ ~
row 6:  ~ ~ ~ , , , ~
```

Safe neighbours from (3,3): **north** (2,3)=`,` , **ne** (2,4)=`,` , **nw** (2,2)=`,`.
**Unsafe**: south, east, west, se, sw — all `~` (water).

Despite explicit coordinate instructions in the system prompt the LLM repeatedly output
`"direction":"east"` or `"direction":"se"`, triggering the "Jump into the water? [y/n]"
confirmation and eventually drowning the character:

```
LLM_RESP: {"action":"move","direction":"east","thought":"Seriously? Still with the welcome barrage? Let's *finally* move east."}
KEYS: '6'(54)
STALL_OVERRIDE: key '4' (was repeating '6')
…
LLM_RESP: {"action":"move","direction":"se","thought":"Seriously? Another keep. Let's *move* southeast, let's go!"}
KEYS: '3'(51)
```

### Root Cause

The system prompt asked the model to perform index arithmetic on the 7-character grid rows
(e.g. "north = row 2, col 3 → read that character"). The 4b-parameter model does not reliably
perform this 2-D lookup under the brevity constraints of a 15-word thought. The model
acknowledges being stuck ("Seriously? Still…") but substitutes narrative wit for the actual
spatial check, defaulting to "east" or "south" heuristically.

### Attempted Mitigations (all partially effective)

| Mitigation | Effect |
|------------|--------|
| Removed `chat` from valid actions | Stopped the initial chat-command spam |
| Raised token limit 192 → 320 | Fixed JSON truncation from long thoughts |
| Added explicit coordinate-math example in prompt | Marginal improvement; model still failed |
| Stall detection + forced west override | Buys time but triggers after 3 bad moves |
| Water-detection message injection | Model reads it; picks water direction anyway |

---

## Screenshots

### 1. Phase 3 — First LLM Turn (early layout, map bled into panel area)

![p3_llm_turn_1](docs/screenshots/p3_llm_turn_1.png)

LLM issued a `chat` command (no NPC adjacent) → "You don't see any suitable conversation."
This revealed the need to remove `chat` from valid actions.

### 2. Phase 5 — Panel wired, map layout fixed (first water prompt)

![p2_game_start_fixed](docs/screenshots/p2_game_start_fixed.png)

Map correctly occupies left 80 cols; Neuro panel at right showing LLM thoughts. The
"Jump into the water?" prompt is already visible — spatial problem starting.

### 3. Phase 5 — Fixed layout with VIEWER > LLM section

![layout_fixed_gameplay](docs/screenshots/layout_fixed_gameplay.png)

Full split-screen layout working. Top-right: "Aldric's thoughts" log. Bottom-right: "VIEWER >
LLM / Type in viewer terminal: > (no message yet)". Map renders correctly without overlap.
Water prompt still present — LLM moving east.

### 4. Stuck loop — Carcassia run

![carcassia_running](docs/screenshots/carcassia_running.png)

After ~100 turns the panel shows 20 identical "Seriously? Still a welcome message…" lines.
Position `(47,53)` unchanged. The model is in a deterministic loop: same map state → same
"east" output → blocked → same map state.

### 5. Stall override and water prompt

![p3_water_denied](docs/screenshots/p3_water_denied.png)

Panel shows diverse thoughts ("East it is!", "Okay lets try…", "Seriously this game is *re…")
indicating the stall override does cycle directions, but after the override the model resets to
its preferred "east" on the next free turn.

---

## Proposed Further Development

### Fix A — Pre-compute `safe_moves` in `GameStateSerializer` (highest impact)

Add a `"safe_moves": ["north","ne","nw"]` array to the JSON state by iterating the 8
neighbours and calling `tile_char()`. The LLM then only needs to **pick from the list** — no
arithmetic required.

```cpp
// In GameStateSerializer::to_json(), after building `nearby`:
struct { int dr, dc; const char* name; } dirs[] = {
    {-1,0,"north"},{1,0,"south"},{0,1,"east"},{0,-1,"west"},
    {-1,1,"ne"},{-1,-1,"nw"},{1,1,"se"},{1,-1,"sw"}};
json safe_moves = json::array();
for (auto& d : dirs) {
    Coordinate co = {player_pos.first+d.dr, player_pos.second+d.dc};
    char ch = tile_char(current_map->at(co));
    if (ch != '~' && ch != '^' && ch != '#') safe_moves.push_back(d.name);
}
state["safe_moves"] = safe_moves;
```

Update system prompt: *"ONLY choose directions that appear in `safe_moves`."*

### Fix B — Server-side direction guard in `StreamerPersona::decide()`

After `LLMActionTranslator::translate()`, check whether the decoded key code maps to a tile
that is `~`/`^`/`#`. If so, override with the first entry from the locally-computed safe list
and log `WATER_OVERRIDE`. This is a hard safety net independent of the LLM's reasoning.

```cpp
// direction→(dr,dc) table, then:
if (is_unsafe_tile(keys[0], pos, current_map)) {
    keys = { first_safe_key(pos, current_map) };
    thought = "[auto-rerouted to safe tile]";
}
```

### Fix C — Upgrade the model

`PetrosStav/gemma3-tools:4b` is a 4-billion-parameter instruct model. Switching to
`llama3.1:8b` or `qwen2.5:7b` (both available via Ollama) would give significantly better
instruction following and spatial reasoning at modest extra latency (~2–3 s/turn vs ~1 s/turn
on the current GPU).

### Fix D — Thought log persistence across runs

Currently `logs/neuro_debug.log` opens in append mode but the game binary is in the working
directory. Add a dated filename (`neuro_YYYYMMDD_HHMMSS.log`) so each run is isolated and
post-mortem analysis is easier.

### Fix E — Confirm-prompt auto-answer

The game uses y/n confirmation for dangerous actions (e.g. water jump). The current code does
not detect these. Add a check in `StreamerPersona::decide()`: if `recent_messages` contains
`"[y/n]"`, automatically enqueue `'n'` before sending state to the LLM.

---

## File Change Summary

| File | Change |
|------|--------|
| `premake4.lua` | Added `neuro/include`, `third_party` includedirs; `ENABLE_NEURO` in CursesDebug |
| `include/ClassIdentifiers.hpp` | Added `CLASS_ID_LLM_KEYBOARD_CONTROLLER = 309` |
| `swyrm.ini` | Added `neuro_enabled=1` |
| `source/ShadowOfTheWyrm.cpp` | Controller swap on startup |
| `engine/source/Game.cpp` | `StreamerPersona::instance().decide()` before `get_decision()` |
| `engine/source/MessageManager.cpp` | `MessageObserver::instance().on_message()` hook |
| `display/source/CursesDisplay.cpp` | Neuro panel creation, width caps, VIEWER section |
| `neuro/include/*.hpp` | 8 new headers (config, controller, observer, clients, serializer, translator, persona) |
| `neuro/source/*.cpp` | 8 new implementations |
| `third_party/httplib.h` | Vendored httplib |
| `data/neuro_persona.txt` | System prompt (multiple iterations) |
| `tools/viewer_input.sh` | Operator chat-input helper |
| `CLAUDE.md` | Repo reference for AI assistants |
| `PLAN.md` | Original 5-phase design document |

---

## Conclusion

The plumbing is complete and proven: Ollama fires every turn, Qdrant lore queries work, the
TUI panel is visible, and the viewer-input channel is wired. The remaining gap is purely in
LLM spatial cognition. Fixes A + B above are straightforward C++ changes (~60 lines) that
would eliminate the water-death problem without touching the model. Fix C (larger model) would
additionally improve overall gameplay quality and strategic decision-making.
