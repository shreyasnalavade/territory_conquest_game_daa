# Territory Conquest

The existing React/Vite frontend is retained. The authoritative board, rules, turn flow, scoring, capture, and AI now run in a local C++ REST server. The browser renders server-returned state and sends player actions; it does not implement game rules or AI.

## Build and run

Requirements: Node.js/npm, CMake 3.16+, and a C++14 compiler. The project vendors cpp-httplib 0.18.3 in `backend/httplib.h`. CMake selects that HTTP server when the compiler has standard thread support. Older toolchains without C++ threads use the included single-thread localhost server fallback.

### Windows quick start

Open two **new** VS Code PowerShell terminals after opening this workspace:

```powershell
.\start-backend.ps1
```

```powershell
.\start-frontend.ps1
```

If PowerShell blocks the scripts, run each one in its own terminal with a process-scoped execution policy.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\start-backend.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\start-frontend.ps1
```

The backend script uses CMake when available and falls back to MinGW g++ when CMake is absent.

To install CMake for the CMake build path, use WinGet:

```powershell
winget install Kitware.CMake --source winget
```

Alternatively, use the Windows x64 installer from the [official CMake download page](https://cmake.org/download/) and enable **Add CMake to the system PATH**. Open a new VS Code window and verify with `cmake --version`. The g++ fallback remains sufficient to run the game without CMake.

Build and test the C++ backend:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Start the C++ API server in one terminal. With a single-configuration MinGW build on Windows:

```powershell
.\build\territory_server.exe 8080
```

With a Visual Studio multi-configuration build, run `build\Release\territory_server.exe` instead. Then run the preserved frontend in another terminal:

```sh
npm install
npm run dev
```

Open the Vite URL shown in the terminal. Vite proxies `/api/*` to `http://127.0.0.1:8080`. For a production frontend, build with `npm run build`; `npm run preview` also has the local API proxy configured.

For a compiler without CMake available, the verified MinGW fallback can be built directly:

```powershell
g++.exe -std=c++14 -O2 backend/game.cpp backend/main_fallback.cpp -lws2_32 -o backend/territory_server.exe
g++.exe -std=c++14 -O2 backend/game.cpp backend/game_tests.cpp -o backend/territory_tests.exe
.\backend\territory_tests.exe
.\backend\territory_server.exe 8080
```

This workspace has GCC 6.3 without C++ thread support and does not have CMake installed. I verified the C++14 single-thread fallback directly with g++, and verified the CMake configuration is present; the cpp-httplib threaded target and CMake generator could not be built in this environment.

## Project structure

```text
backend/
  game.hpp              C++ game state and public game API
  game.cpp              Board, rules, scoring, BFS/DFS, AI, search, benchmarks
  json.hpp              Small dependency-free JSON parser and serializer
  httplib.h             Vendored cpp-httplib 0.18.3 header
  main.cpp              cpp-httplib REST server (thread-capable C++ toolchains)
  main_fallback.cpp     Single-thread localhost HTTP fallback for older compilers
  game_tests.cpp        Native C++ backend tests
src/
  api/client.js         Fetch wrappers and API errors
  ui/App.jsx            Existing frontend screens, rendering, and event handling
  ui/styles.css         Existing shared styles
  ui/minimal.css        Existing responsive style layer
  ui/api.css            API error feedback
  main.jsx              React entry point
vite.config.js          Vite development and preview API proxy
CMakeLists.txt          C++ targets and CTest configuration
```

The former JavaScript game modules and rule tests under `src/game/` were removed after the API integration so there is no second JavaScript rules or AI implementation.

## REST API

The server binds only to `127.0.0.1` and returns JSON.

| Method | Endpoint | Purpose |
|---|---|---|
| `POST` | `/new-game` | Start a game with `{ "mode":"ai", "size":8, "difficulty":"Medium", "obstacleDensity":0.15 }` |
| `POST` | `/make-move` | Claim a cell with `{ "move":12, "player":1, "expectedRevision":0, "expectedGameId":1 }` |
| `POST` | `/ai-move` | Ask the C++ AI to decide and apply Red's move; include expected game id and revision |
| `GET` | `/game-state` | Fetch board, legal moves, turn, scores, capture bonuses, terminal result, and latest AI statistics |
| `POST` | `/undo` | Undo one PvP move or the last human/computer pair in PvAI; include expected game id and revision |
| `GET` | `/algorithm-stats` | Read latest measured AI statistics |
| `POST` | `/benchmark` | Run Easy, Medium, and Hard C++ AI strategies on a generated comparison board |
| `GET` | `/health` | Health check; returns `{ "status":"ok", "backend":"C++" }` |

Successful game actions return the complete state. Board cells are numeric (`0` empty, `1` Blue, `2` Red, `3` obstacle). `turn` is `1` or `2`; `winner` is `null`, `0` for draw, `1` Blue, or `2` Red. Each owned cell is worth one point. Cells claimed through enclosure earn one additional point each. The `scores` object includes `blueCaptureBonus` and `redCaptureBonus`, which are already included in the player totals. Responses include `blueMoves`, `redMoves`, `scores`, `gameOver`, `skipped`, `revision`, `gameId`, and `algorithmStats`. Move/undo requests with stale revisions return HTTP 409 and the current state to prevent duplicate or outdated updates.

## C++ algorithms

- **Greedy / Easy:** scores legal Red moves using immediate territory, capture, mobility, and opponent mobility.
- **Minimax / Medium:** searches up to six plies using iterative deepening, memoization, and alpha-beta pruning. Red maximizes and Blue minimizes. The search keeps the last completed depth if it reaches its time or node budget.
- **Hard search:** iterative deepening within a budget of roughly 550 ms and at most 120,000 nodes per move. A graded Voronoi evaluation uses BFS distances, values exclusive territory above contested cells, and discounts narrow distance leads. Alpha-beta searches promising moves first and reuses results from a transposition table keyed by board, player, and capture bonus, with the searched depth stored in each entry. Hard keeps the last fully searched move if either budget runs out. When the remaining moves fit inside the budget, it searches to the actual final score.
- **Enclosure planning:** once both players' remaining empty cells are separate, all three difficulties plan Red's move order to earn capture bonuses. Easy stays greedy while the territories are contested.
- **BFS:** finds connected neutral regions, board-edge contact, and single-player enclosures.
- **DFS:** traverses connected owned territory through orthogonal neighbors.

The API reports measured candidates, nodes, unique states, cache hits/misses, pruned nodes, search depth, strategy, and elapsed time. BFS is O(V + E). Greedy is approximately O(BV); depth-d game-tree search is worst-case O(B^d V), before pruning and memoization.

## Verification performed

- Native C++ backend tests: 48 checks passed, covering all board sizes, PvAI/PvP, each difficulty, legal turns and passes, terminal scoring/winner, capture, DFS, undo availability and restoration, stale revision rejection, and C++ benchmark output.
- Built `backend/territory_server.exe` with `g++ -std=c++14 -O2` and the available MinGW fallback server.
- Exercised `/health`, `/new-game`, `/make-move`, `/ai-move`, `/algorithm-stats`, `/benchmark`, and `/undo` over HTTP. The Hard response reported `Iterative Minimax + DP + alpha-beta` and explored nodes.
- Vite production build passed, and the Vite `/api/health` proxy returned the C++ backend response.
- No browser automation or screenshot-based visual check was available in this workspace.
