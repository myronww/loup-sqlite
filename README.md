# loup-sqlite

A pure-Loup port of [SQLite](https://sqlite.org) 3.46.0 that stays file-format compatible with C SQLite. It
serves Loup programs (directly, or through `loup.db`) and Helios userspace.

Status: foundations. The plan is in [docs/ROADMAP.md](docs/ROADMAP.md) and is tracked on the LinkAI board of the
`loup-sqlite` project.

## Layout

| Path | What |
|---|---|
| `packages/sqlite/` | The `sqlite` Loup package (`host.native` modules, `.lphc`); tests in `packages/sqlite/tests/*_test.lpscr`, and those that need system calls in `tests/native/` |
| `packages/loup/db/` | `loup.db`, the pool that the Loup package reference specifies, and its SQLite driver `loup.db.sqlite` |
| `apps/sqlite3/` | The `sqlite3` command-line shell (decision 0017); its cases in `tests/` |
| `oracle/` | Reference C SQLite 3.46.0 with the port's compile options, the SQL corpus and its goldens ([oracle/README.md](oracle/README.md)) |
| `probes/` | Small programs that pin the Loup behaviour the port relies on; rerun them on each Loup release |
| `bench/` | Performance benchmarks of Loup building blocks |
| `scripts/test.sh` | Every gate: `loup check`, `loup test`, the probes, the oracle goldens |
| `docs/porting-guide.md` | How C becomes Loup in this port: read it before porting a module |
| `docs/ROADMAP.md` | Roadmap v1: epics, segments and tasks |
| `docs/platform/` | What Loup and Helios offer the port, measured |
| `docs/decisions/` | Design decisions, numbered |

## Build and test

Needs a Loup newer than 1.36.1 (`loup --version`): that release checks the port and runs its interpreted tests, but its
native compiler cannot build it. The official installer puts Loup in `~/.loup/bin`.
Last tested with Loup main of 2026-12-28 (082df382c, which calls itself 1.36.2).

```sh
oracle/build.sh     # once: fetch and build reference SQLite (about 3 minutes)
scripts/test.sh
```

## Use

Add this repo's `packages/` directory to `LOUPPATH`.

```
from sqlite import (Database, Value, ConstraintError);

func main(): int {
    with (db = Database.open("app.db")) {
        db.execute("CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY, name TEXT UNIQUE, age, photo)");
        db.transaction(func(d: Database): int {
            return d.execute("INSERT INTO users(name, age, photo) VALUES (?, ?, ?)",
                             ["Ada", 36, Value.Blob([1, 2, 3])]).changes;
        });
        for (row in db.query("SELECT name, age FROM users WHERE age > :min", named = {"min": 30})) {
            println(row["name"].asText() + " " + row["age"].to_string());
        }
        try {
            db.execute("INSERT INTO users(name) VALUES (?)", ["Ada"]);
        } catch (ConstraintError as e) {
            println(e.message);     # UNIQUE constraint failed: users.name
        }
        db.createFunction("twice", 1, func(a: list[Value]): Value { return Value.Integer(a[0].asInt() * 2); });
    }
    return 0;
}
```

The command-line shell is `apps/sqlite3`: `loup build` there makes the program `sqlite3`, with C's options, dot-commands
and output.

`packages/sqlite/client/database.lphc` documents the rest: prepared statements, rows one at a time, aggregate and window
functions, collations, hooks, blobs, backup. Files need a native build (`loup build`); `loup run` has databases in memory
only. The functions of SQLite's C API are in `sqlite.api` (decision 0014).

Threads can use SQLite in programs built with `loup build --runtime libos`: each with a `Database` of its own, or
together with one (decision 0016). Give each thread rows and lists of its own: Loup may crash when two threads use one
list of strings or objects at the same time. In other builds one thread at a time may use it, and `threadsafe()` of
`sqlite.api.connection` is 0.

Programs with async code use the pool of `loup.db`, and are built with `loup build --runtime libos`:

```
from loup.db import (Pool, Transaction);
from loup.db.sqlite import (registerSqlite);

async func main(): Task[void] {
    registerSqlite();
    let pool = await Pool.connect("sqlite:app.db", maxSize = 10);
    let rows = await pool.query("SELECT id, name FROM users WHERE age > $1", [30]);
    for (row in rows) { println(row.get("name").asText()); }
    await pool.transaction(async func(tx: Transaction): int {
        return await tx.execute("UPDATE users SET age = age + 1");
    });
    await pool.close();
}
```

## License

SQLite is in the public domain. This port follows it.
