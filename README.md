# TicketSystem

Multi-agency ticket reservation simulator in C using POSIX threads, mutexes, condition variables, and semaphores.

## Structure

- `include/ticket_system.h` — Shared types, constants, and module declarations
- `src/database.c` — Trip database, `reserver`, `annuler`, `consulter`, `transferer_place`, and Parts 1–2 demos
- `src/fair_lock.c` — Ticket-ordered `VerrouEquitable` and Part 3 reader/writer benchmark
- `src/round_trip.c` — Ordered-lock and `trylock` round-trip reservations and Part 5 deadlock demo
- `src/buffers.c` — Bounded agency ring buffers (`TamponAgence`) and reception/counter threads
- `src/journal.c` — Asynchronous `journal.log` writer thread
- `src/main.c` — CLI options, simulation runner, interactive mode, and final audit

## Build & Run

```sh
make
./build/systeme
```

### CLI Options

- `--no-demos`: Skip Parts 1, 2, 3, and 5 demonstrations
- `--seed <n>`: Set RNG seed (default: `42`)
- `--interactive`: Launch interactive terminal menu
- `--help`: Show usage
