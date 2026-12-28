"""shelf-agent entry point.

Environment (development/tests only):
    SHELF_AGENT_API_BASE   Messages API base URL (default https://api.anthropic.com); the mock lives on 127.0.0.1
    SHELF_AGENT_FAKE_KEY   key to send, honoured only when SHELF_AGENT_API_BASE is a loopback address
    SHELF_AGENT_DRY_RUN=1  consequential tools are logged instead of executed (harness screenshots)
"""
import argparse
import asyncio
import os
import signal
import sys

from . import MODEL, config
from .api import DEFAULT_BASE, MessagesClient
from .engine import Engine
from .keyring import provider_from_env
from .system import Executor, Result


class DryRunExecutor(Executor):
    """Consequential operations still require a grant, then only log what would have run."""

    async def shell(self, command, cwd, grant):
        self.guard.consume(grant)
        print(f"shelf-agent: [dry run] would run in {cwd}: {command}", flush=True)
        return Result(0, "(dry run: nothing was executed)")

    async def write_file(self, path, content, append, grant):
        self.guard.consume(grant)
        print(f"shelf-agent: [dry run] would write {len(content)} chars to {path}", flush=True)
        return Result(0, "(dry run)")

    async def move(self, src, dst, grant):
        self.guard.consume(grant)
        print(f"shelf-agent: [dry run] would move {src} -> {dst}", flush=True)
        return Result(0, "(dry run)")

    async def close_window(self, wid, grant):
        self.guard.consume(grant)
        print(f"shelf-agent: [dry run] would close window {wid}", flush=True)
        return Result(0, "(dry run)")

    async def trash(self, path, grant):
        self.guard.consume(grant)
        print(f"shelf-agent: [dry run] would trash {path}", flush=True)
        return Result(0, "(dry run)")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="shelf-agent", description="Jarvis assistant daemon (D-Bus org.shelf.Agent1)")
    ap.add_argument("--api-base", default=os.environ.get("SHELF_AGENT_API_BASE", DEFAULT_BASE))
    ap.add_argument("--dry-run", action="store_true", default=os.environ.get("SHELF_AGENT_DRY_RUN") == "1")
    ap.add_argument("--version", action="version", version=f"shelf-agent ({MODEL})")
    args = ap.parse_args(argv)
    try:
        from .service import serve
    except ImportError as e:
        print(f"shelf-agent: missing dependency ({e}); install python-dbus-next", file=sys.stderr)
        return 2

    def make_engine(sink):
        executor = DryRunExecutor() if args.dry_run else Executor()
        return Engine(sink, executor=executor, client=MessagesClient(args.api_base),
                      key_provider=provider_from_env(args.api_base), data_dir=config.data_dir())

    loop = asyncio.new_event_loop()
    asyncio.set_event_loop(loop)
    main_task = loop.create_task(serve(make_engine))
    for sig in (signal.SIGTERM, signal.SIGINT):
        loop.add_signal_handler(sig, main_task.cancel)
    try:
        return loop.run_until_complete(main_task)
    except asyncio.CancelledError:
        return 0
    finally:
        pending = [t for t in asyncio.all_tasks(loop) if not t.done()]
        for t in pending:
            t.cancel()
        if pending:
            loop.run_until_complete(asyncio.gather(*pending, return_exceptions=True))
        loop.close()


if __name__ == "__main__":
    sys.exit(main())
