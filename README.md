# loup-sqlite

A pure-Loup port of [SQLite](https://sqlite.org) 3.46.0 that stays file-format compatible with C SQLite. It
serves Loup programs (through `loup.db`) and Helios userspace.

Status: foundations. The plan is in [docs/ROADMAP.md](docs/ROADMAP.md) and is tracked on the LinkAI board of the
`loup-sqlite` project.

## Layout

| Path | What |
|---|---|
| `packages/sqlite/` | The `sqlite` Loup package (`host.native` modules, `.lphc`); tests in `packages/sqlite/tests/*_test.lpscr`, and those that need system calls in `tests/native/` |
| `oracle/` | Reference C SQLite 3.46.0 with the port's compile options, the SQL corpus and its goldens ([oracle/README.md](oracle/README.md)) |
| `probes/` | Small programs that pin the Loup behaviour the port relies on; rerun them on each Loup release |
| `bench/` | Performance benchmarks of Loup building blocks |
| `scripts/test.sh` | Every gate: `loup check`, `loup test`, the probes, the oracle goldens |
| `docs/porting-guide.md` | How C becomes Loup in this port: read it before porting a module |
| `docs/ROADMAP.md` | Roadmap v1: epics, segments and tasks |
| `docs/platform/` | What Loup and Helios offer the port, measured |
| `docs/decisions/` | Design decisions, numbered |

## Build and test

Needs Loup 1.36.1 or later (`loup --version`); the official installer puts it in `~/.loup/bin`.

```sh
oracle/build.sh     # once: fetch and build reference SQLite (about 3 minutes)
scripts/test.sh
```

To use the package from another Loup project, add this repo's `packages/` directory to `LOUPPATH` and import by
full name: `from sqlite.version import (SQLITE_VERSION);`.

## License

SQLite is in the public domain. This port follows it.
