"""Synthetic tests for the standalone selector (no engine, server, or models)."""
from dataclasses import replace
from unittest.mock import patch
import unittest

from shelf_agent.router import Budget, Model, Snapshot, classify, decide, eligible

LOCAL = "http://127.0.0.1:11434"


def model(name="small:test", level="simple", context=4096, ram=100, vram=0, caps=("completion",)):
    return Model(name, level, context, ram, vram, frozenset(caps),
                 installed=True, enabled=True, verified_local=True, resident=True,
                 cpu_only=vram == 0)


SMALL = model()
NORMAL = model("normal:test", "normal", 8192, 200)
COMPLEX = model("complex:test", "complex", 16384, 400, caps=("completion", "tools"))
VISION = model("vision:test", "normal", 8192, 300, caps=("completion", "vision"))
GPU = model("gpu:test", "normal", 8192, 100, 50)
STATE = Snapshot("auto", (SMALL, NORMAL, COMPLEX, VISION, GPU), Budget(1000, 1000))


class Policy(unittest.TestCase):
    def select(self, text="hello", state=STATE, url=LOCAL, **kw):
        return decide(state, text, url, **kw)

    def test_bilingual_complexity(self):
        for phrase in ("hola", "buenos días", "define nube", "hello", "translate cat to Spanish"):
            with self.subTest(phrase=phrase):
                self.assertEqual(classify(phrase), "simple")
        for phrase in ("analiza las regresiones", "por favor audita esto", "design the architecture", "debug this"):
            with self.subTest(phrase=phrase):
                self.assertEqual(classify(phrase), "complex")
        self.assertEqual(classify("write a short poem about a tree"), "normal")

    def test_simple_and_cost(self):
        self.assertEqual(self.select().model, SMALL.name)
        self.assertEqual(self.select("write a short poem").model, GPU.name)

    def test_complexity_floor_not_downgraded(self):
        r = self.select("debug this", state=replace(STATE, budget=Budget(300,1000)))
        self.assertEqual((r.backend,r.context,r.model), ("unavailable",16384,None))
        self.assertEqual(self.select("debug this").model, COMPLEX.name)

    def test_tools_and_vision(self):
        self.assertEqual(self.select("abre el archivo").model, COMPLEX.name)
        self.assertEqual(self.select("hello", vision=True).model, VISION.name)
        self.assertEqual(self.select("hello", vision=True, tools=True).backend, "unavailable")
        self.assertEqual(self.select("hello", tools=True).required, frozenset({"tools"}))

    def test_attachment_floor_and_context(self):
        self.assertNotEqual(self.select("hello", attached_text=True).model, SMALL.name)
        self.assertEqual(self.select("hello", minimum_context=16385).backend, "unavailable")

    def test_profile_power_manual(self):
        self.assertNotEqual(self.select(state=replace(STATE,profile="power")).model,SMALL.name)
        self.assertEqual(self.select(state=replace(STATE,profile="manual",manual=VISION.name)).model,VISION.name)
        self.assertEqual(self.select(state=replace(STATE,profile="manual",manual="unknown:test")).backend,"unavailable")
        self.assertEqual(self.select("debug this",state=replace(STATE,profile="manual",manual=SMALL.name)).backend,"unavailable")

    def test_gaming_verified_cpu_only(self):
        self.assertEqual(self.select("write a short poem",state=replace(STATE,profile="gaming")).model,NORMAL.name)
        state=replace(STATE,profile="gaming",models=(replace(SMALL,cpu_only=False),GPU))
        self.assertEqual(self.select(state=state).backend,"unavailable")

    def test_disabled_unknown_profile(self):
        for p in ("off","unknown",""):
            with self.subTest(p=p):
                self.assertEqual(self.select(state=replace(STATE,profile=p)).backend,"unavailable")
        self.assertEqual(eligible(replace(STATE,profile="off")),[])

    def test_verified_resident_only(self):
        for key in ("installed","enabled","verified_local","resident"):
            for value in (False,1,None):
                with self.subTest(key=key,value=value):
                    state=replace(STATE,models=(replace(SMALL,**{key:value}),))
                    self.assertEqual(self.select(state=state).backend,"unavailable")

    def test_resource_budget_unknown_or_invalid(self):
        for ram in (None,0,True,-1,99,"1000"):
            with self.subTest(ram=ram):
                self.assertEqual(self.select(state=replace(STATE,budget=Budget(ram,1000))).backend,"unavailable")
        state=replace(STATE,models=(GPU,),budget=Budget(1000,None))
        self.assertEqual(self.select("write a short poem",state=state).backend,"unavailable")
        self.assertEqual(self.select(state=replace(STATE,models=(SMALL,),budget=Budget(100,None))).model,SMALL.name)

    def test_model_shape_and_completion(self):
        for change in ({"context":True},{"ram_mib":"100"},{"ram_mib":0},{"vram_mib":-1},
                       {"capabilities":frozenset({"tools"})},{"context":4095},{"level":"other"},
                       {"thinking_modes":frozenset({1})}):
            with self.subTest(change=change):
                self.assertEqual(self.select(state=replace(STATE,models=(replace(SMALL,**change),))).backend,"unavailable")

    def test_cloud_alias_and_invalid_name(self):
        for name in ("tiny:cloud","tiny:test-cloud","tiny:cloud:local","tiny:test:local","untagged"," tiny:test","tiny:test "):
            with self.subTest(name=name):
                self.assertEqual(self.select(state=replace(STATE,models=(replace(SMALL,name=name),))).backend,"unavailable")

    def test_duplicate_identity_is_ambiguous(self):
        for twin in (SMALL,replace(SMALL,name="Small:test",enabled=False)):
            self.assertEqual(self.select(state=replace(STATE,models=(SMALL,twin))).backend,"unavailable")

    def test_equal_cost_is_deterministic(self):
        a,b=replace(SMALL,name="a:test"),replace(SMALL,name="b:test")
        for profile in ("eco","auto"):
            for order in ((a,b),(b,a)):
                self.assertEqual(self.select(state=replace(STATE,profile=profile,models=order)).model,a.name)

    def test_clarify_not_execute(self):
        for phrase in ("","hazlo","borra eso","open it"):
            self.assertEqual(self.select(phrase).backend,"clarify")
        self.assertEqual(self.select("delete my file",fast_hit=True).backend,"direct")
        self.assertEqual(self.select("delete my file").required,frozenset({"tools"}))

    def test_reasoning_budget_not_forced_off(self):
        thinking=replace(SMALL,thinking_modes=frozenset({True,False}))
        self.assertEqual(self.select(state=replace(STATE,models=(thinking,))).thinking_budget,1024)
        self.assertIsNone(self.select().thinking_budget)
        state=replace(STATE,models=(replace(COMPLEX,thinking_modes=frozenset({True})),))
        self.assertEqual(self.select("audit the code",state=state).thinking_budget,2048)

    def test_loopback_only(self):
        for url in ("","https://127.0.0.1:11434","http://example.test:11434","http://127.0.0.1:11434/path",
                    "http://user@127.0.0.1:11434","http://127.0.0.1:bad"):
            with self.subTest(url=url):
                self.assertEqual(self.select(url=url).backend,"unavailable")
        self.assertEqual(self.select(url="http://[::1]:11434").model,SMALL.name)

    def test_malformed_boundary_fails_closed(self):
        for kw in ({"vision":1},{"tools":"yes"},{"attached_text":None},{"minimum_context":-1},{"minimum_context":True}):
            with self.subTest(kw=kw):
                self.assertEqual(self.select(**kw).backend,"unavailable")
        self.assertEqual(eligible(STATE,rank=3),[])
        self.assertEqual(eligible(None),[])
        self.assertEqual(self.select(state=replace(STATE,models=[])).backend,"unavailable")

    def test_never_probes_or_runs_anything(self):
        with patch("socket.create_connection",side_effect=AssertionError("network")), \
             patch("socket.getaddrinfo",side_effect=AssertionError("DNS")), \
             patch("subprocess.Popen",side_effect=AssertionError("process")), \
             patch("shelf_agent.ollama.call",side_effect=AssertionError("provider")):
            self.assertEqual(self.select().backend,"local")
            self.assertEqual(self.select(url="http://example.test").backend,"unavailable")
            self.assertEqual(self.select("hazlo").backend,"clarify")


if __name__ == "__main__":
    unittest.main()
