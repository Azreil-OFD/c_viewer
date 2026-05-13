# Memory Bank

Project context for AI coding agents. Read these files at the start of a session
to restore full understanding of the project without reading all source code.

## Files

| File | What it contains |
|---|---|
| `projectbrief.md` | What the project is, purpose, scope constraints, success criteria |
| `productContext.md` | Why it exists, user roles, key design decisions |
| `systemPatterns.md` | Architectural patterns, RAII, cleanup ordering invariant, conventions |
| `techContext.md` | Stack, dependencies, platform matrix, video format requirements |
| `activeContext.md` | Current state, recently completed work, known limitations, next steps |
| `progress.md` | Checklist of done / not-done work items |

## Reading order

For a new agent starting work:

1. `projectbrief.md` — understand the goal
2. `techContext.md` — understand the constraints
3. `systemPatterns.md` — understand how the code is structured
4. `activeContext.md` — understand what was last worked on
5. `progress.md` — understand what's done and what's left

Then read source files as needed:
- `src/config.h` — all constants
- `src/kiosk_player.cpp` — main logic
- `src/bundle_reader.cpp` — bundle format implementation
- `docs/` — design rationale
