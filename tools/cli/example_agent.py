"""Play the opening with the bundled CLI. Defaults to a temporary profile."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def play(data_root):
    exe = Path(__file__).resolve().parent / "pvz-cli.exe"
    with subprocess.Popen([str(exe), "--data-root", str(data_root)], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as game:
        def receive():
            line = game.stdout.readline()
            if not line:
                raise RuntimeError("CLI closed before responding")
            result = json.loads(line)
            if not result["ok"]:
                raise RuntimeError(result.get("error"))
            return result["state"]

        def call(cmd, **fields):
            game.stdin.write(json.dumps(dict(cmd=cmd, **fields)) + "\n")
            game.stdin.flush()
            return receive()

        ready = receive()
        assert ready["build"] == 124
        state = call("new_run", mode=2, tier=4, random_buffs=True)
        for _ in range(140):
            choice, picker = state["choice"], state["chooser"]
            if choice:
                item = next(x for x in choice["items"] if x["id"] not in (-1, 65535))
                state = call("act", action="choice", choice_id=choice["choice_id"], index=item["index"])
            elif picker and picker["interactive"] and not picker["in_flight"]:
                if picker["selected"] == picker["required"]:
                    state = call("start")
                else:
                    card = next(x for x in picker["available"] if x["state"] == 3)
                    state = call("seed", seed=card["seed"])
            elif state["scene"] == 3 and not state["dialogs"]:
                break
            else:
                state = call("step", frames=30 if picker else 100)
        else:
            raise RuntimeError("opening still pending, check the current dialog")
        board = state["board"]
        sunflower = next((c for c in board["packets"] if c["seed"] == 1), None)
        if sunflower and sunflower["active"] and sunflower["cost"] <= board["sun"]:
            state = call("act", action="plant", board_id=board["board_id"],
                         slot=sunflower["slot"], row=2, col=0)
        state = call("advance", frames=1500, events=7)
        for coin in state["board"]["coins"]:
            if any(item["id"] == coin["id"] for item in state["board"]["coins"]):
                state = call("collect", coin_id=coin["id"])
        call("save")
        call("screenshot")
        print(json.dumps({"build": state["build"], "tier": state["run"]["tier"],
                          "random": state["run"]["random_buffs"], "tick": state["tick"],
                          "plants": len(state["board"]["plants"]), "sun": state["board"]["sun"]}))
        call("quit")
        if game.wait(timeout=20):
            raise RuntimeError("CLI failed to shut down")


if __name__ == "__main__":
    if len(sys.argv) == 2:
        play(Path(sys.argv[1]).resolve())
    else:
        with TemporaryDirectory(prefix="pvz-cli-example-") as root:
            play(root)
