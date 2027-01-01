"""Actual upstream Engine + localturn + HTTP fake. No actual provider or host actions."""
import asyncio
from copy import deepcopy
import hashlib
import threading
import unittest
from unittest.mock import AsyncMock, Mock, patch

from fake_ollama import FakeOllama, model
from helpers import cleanup_all, make_engine, run, assert_no_unconfirmed
from shelf_agent import config, ollama, resident_router
from shelf_agent.engine import Turn

MODELS = [
    model("small:test",tools=False,limit=4096,window=4096,size=100*1024*1024),
    model("normal:test",tools=True,limit=8192,window=8192,size=200*1024*1024),
    model("complex:test",tools=True,limit=16384,window=16384,size=400*1024*1024),
    model("vision:test",tools=True,pictures=True,limit=8192,window=8192,size=300*1024*1024),
]


class ResidentFake(FakeOllama):
    def __init__(self, script=None, **kw):
        super().__init__(script=script,models=MODELS,**kw)
        self.loaded = set(self.models)
        self.ids = {n:hashlib.sha256(n.encode()).hexdigest() for n in self.models}
        self.overrides = {}
        self.after_send = None
        self.show_models = []
    def reply(self,h,path,body):
        if path in ("/api/tags","/api/ps"):
            self.seen.append(path)
            names = list(self.models) if path == "/api/tags" else sorted(self.loaded)
            rows = []
            for n in names:
                m = self.models[n]
                row = {"name":n,"model":n,"digest":self.ids[n],"size":m["size"]}
                if path == "/api/ps":
                    row.update(context_length=self.window(m), size_vram=0)
                row.update(self.overrides.get((path,n),{}))
                rows.append(row)
            h._json(200,{"models":rows})
            return True
        if path == "/api/show":
            self.show_models.append(body.get("model"))
        if path == "/v1/messages" and self.after_send:
            callback,self.after_send=self.after_send,None
            callback()
        return super().reply(h,path,body)


def setup(fake, policy=None, files=None):
    s=config.Settings(authMode="local",memory=False)
    s.adaptiveRouter={"enabled":True,"profile":"auto","isolatedCpuServer":True,"manual":"",
        "models":{
            "small:test":{"level":"simple","context":4096,"ramMiB":200},
            "normal:test":{"level":"normal","context":8192,"ramMiB":400},
            "complex:test":{"level":"complex","context":16384,"ramMiB":800},
            "vision:test":{"level":"normal","context":8192,"ramMiB":600},
        }}
    for n,spec in s.adaptiveRouter["models"].items():
        spec["digest"]=fake.ids[n]   # synthetic identity, never a real deployment pin
    e,sink,ex,timeline=make_engine(None,local=fake,settings=s,model="",policy=policy,files=files)
    # No real credentials/cloud/MCP even if code regresses.
    e.key_provider.get=AsyncMock(side_effect=AssertionError("credential read"))
    e.client.stream=AsyncMock(side_effect=AssertionError("cloud prompt"))
    e.mcp.sync=AsyncMock(side_effect=AssertionError("MCP connection"))
    return e,sink,ex,timeline,s


def messages(fake):
    return [r["body"] for r in fake.requests if r["path"]=="/v1/messages"]


def use(name, **inp):
    return {"id":"tool-test","name":name,"input":inp}


class ResidentIntegration(unittest.TestCase):
    def tearDown(self):
        cleanup_all()

    def ask(self,e,text="hello",**kw):
        with patch("shelf_agent.resident_router.available_ram",return_value=4096), \
             patch("shelf_agent.ollama.prepare",side_effect=AssertionError("prepare/load")):
            return run(e.ask("",text,**kw))

    def no_provider(self,o,e,sink):
        self.assertFalse(messages(o))
        self.assertFalse(o.leaks)
        self.assertNotIn("/api/generate",o.seen)
        self.assertNotIn("/api/create",o.seen)
        self.assertTrue(sink.of("error"))
        self.assertIsNone(e._adaptive_owner)
        e.key_provider.get.assert_not_awaited()
        e.client.stream.assert_not_awaited()
        e.mcp.sync.assert_not_awaited()

    def test_selects_simple_normal_complex_without_prepare(self):
        for text,expected in (("hello","small:test"),("write a short poem","normal:test"),("debug this","complex:test")):
            with self.subTest(text=text), ResidentFake([{"text":"Neutral result."}]) as o:
                e,sink,_,_,s=setup(o)
                cid=self.ask(e,text)
                self.assertEqual(sink.of("error"),[])
                self.assertEqual(sink.text(),"Neutral result.")
                self.assertEqual([x["model"] for x in messages(o)],[expected+":local"])
                self.assertTrue(e.conversations[cid].local)
                self.assertFalse(o.leaks)
                self.assertTrue(all(x.endswith(":local") for x in o.show_models))
                self.assertNotIn("/api/generate",o.seen)
                e.mcp.sync.assert_not_awaited()
                e.key_provider.get.assert_not_awaited()
                self.assertIsNone(e._adaptive_owner)

    def test_fastpath_still_works_before_metadata_and_auth(self):
        with ResidentFake([]) as o:
            e,sink,ex,_,s=setup(o)
            s.authMode="auto"
            self.ask(e,"set volume to 40%")
            self.assertTrue(sink.of("done"))
            self.assertEqual(o.seen,[])
            self.assertTrue(ex.commands)

    def test_invalid_or_nonlocal_config_stops_before_probes(self):
        for mutation in (lambda s:setattr(s,"authMode","auto"),lambda s:setattr(s,"adaptiveRouter",{"enabled":"yes"}),
                         lambda s:setattr(s,"localUrl","http://example.test:11434"),
                         lambda s:s.adaptiveRouter.update(profile="off"),
                         lambda s:s.adaptiveRouter.update(isolatedCpuServer=False),
                         lambda s:s.adaptiveRouter.update(manual="missing:test",profile="manual")):
            with self.subTest(mutation=mutation), ResidentFake([]) as o:
                e,sink,_,_,s=setup(o); mutation(s); self.ask(e)
                self.no_provider(o,e,sink)
                self.assertEqual(o.seen,[])

    def test_no_resident_no_cold_load(self):
        with ResidentFake([]) as o:
            o.loaded.clear(); e,sink,_,_,_=setup(o)
            self.ask(e); self.no_provider(o,e,sink)

    def test_unknown_budget_no_probes(self):
        with ResidentFake([]) as o:
            e,sink,_,_,_=setup(o)
            with patch("shelf_agent.resident_router.available_ram",return_value=None):
                run(e.ask("","hello"))
            self.no_provider(o,e,sink)
            self.assertEqual(o.seen,[])

    def test_overbudget_and_no_complex_downgrade(self):
        with ResidentFake([]) as o:
            e,sink,_,_,_=setup(o)
            with patch("shelf_agent.resident_router.available_ram",return_value=300):
                run(e.ask("","debug this"))
            self.no_provider(o,e,sink)

    def test_digest_window_vram_and_cloud_fail_closed(self):
        for fields in ({"digest":"different"},{"context_length":4097},{"size_vram":1},{"remote_host":"https://example.test"},{"size":0}):
            with self.subTest(fields=fields), ResidentFake([]) as o:
                e,sink,_,_,s=setup(o)
                s.adaptiveRouter["profile"]="manual";s.adaptiveRouter["manual"]="small:test"
                o.overrides[("/api/ps","small:test")]=fields
                self.ask(e);self.no_provider(o,e,sink)

    def test_preselection_alias_change_invalidates_measured_bound(self):
        with ResidentFake([]) as o:
            e,sink,_,_,s=setup(o)
            s.adaptiveRouter.update(profile="manual",manual="small:test")
            o.ids["small:test"]="a"*64  # tags and ps agree, but not measured identity
            self.ask(e);self.no_provider(o,e,sink)
            self.assertEqual(o.show_models,[])

    def test_missing_or_malformed_measured_digest_no_probe(self):
        for invalid in (None,"", "x"*64, 42):
            with self.subTest(invalid=invalid), ResidentFake([]) as o:
                e,sink,_,_,s=setup(o)
                if invalid is None:
                    s.adaptiveRouter["models"]["small:test"].pop("digest")
                else:
                    s.adaptiveRouter["models"]["small:test"]["digest"]=invalid
                self.ask(e);self.no_provider(o,e,sink)
                self.assertEqual(o.seen,[])

    def test_conflicting_ps_duplicate_identity(self):
        class Duplicate(ResidentFake):
            def reply(self,h,path,body):
                if path == "/api/ps":
                    n="small:test";m=self.models[n]
                    a={"name":n,"model":n,"digest":self.ids[n],"size":m["size"],
                       "context_length":4096,"size_vram":0}
                    h._json(200,{"models":[a,dict(a,digest="b"*64)]})
                    return True
                return super().reply(h,path,body)
        with Duplicate([]) as o:
            e,sink,_,_,s=setup(o);self.ask(e);self.no_provider(o,e,sink)

    def test_older_server_no_unsafe_show_retry(self):
        with ResidentFake([],old=True) as o:
            e,sink,_,_,_=setup(o);self.ask(e);self.no_provider(o,e,sink)
            self.assertEqual(o.show_models,["small:test:local"])

    def test_stale_capability_after_selection_stops_before_prompt(self):
        class Changes(ResidentFake):
            def reply(self,h,path,body):
                if path == "/api/show" and body.get("model") == "small:test:local" and self.show_models:
                    self.models["small:test"]["capabilities"]=[]
                return super().reply(h,path,body)
        with Changes([]) as o:
            e,sink,_,_,s=setup(o)
            s.adaptiveRouter.update(profile="manual",manual="small:test")
            self.ask(e);self.no_provider(o,e,sink)
            self.assertGreaterEqual(len(o.show_models),2)

    def test_current_history_image_requires_vision_without_silent_drop(self):
        with ResidentFake([]) as o:
            e,sink,_,_,s=setup(o)
            o.loaded.discard("vision:test")
            conv=e._conversation("")
            conv.add_user([{"type":"image","source":{"type":"base64","media_type":"image/png","data":"neutral"}}])
            with patch("shelf_agent.resident_router.available_ram",return_value=4096):
                run(e.ask(conv.id,"what is this?"))
            self.no_provider(o,e,sink)

    def test_contested_metadata_after_answer_prevents_any_tool(self):
        reply=[{"tool_uses":[use("run_shell_command",command="echo QA")]}]
        with ResidentFake(reply) as o:
            e,sink,ex,tl,s=setup(o,policy=lambda *_:True)
            o.after_send=lambda:o.ids.update({"normal:test":"f"*64})
            self.ask(e,"create a file")
            self.assertEqual(len(messages(o)),1)
            self.assertEqual(sink.of("tool_request"),[])
            self.assertFalse([x for x in tl if x[0]=="exec"])
            self.assertTrue(sink.of("error"))

    def test_approval_stays_in_upstream_guard(self):
        for approve in (False,True):
            with self.subTest(approve=approve), ResidentFake([{"tool_uses":[use("run_shell_command",command="echo QA")]},{"text":"Done."}]) as o:
                e,sink,ex,tl,s=setup(o,policy=lambda *_:approve)
                self.ask(e,"create a file")
                self.assertEqual(len(messages(o)),2)
                self.assertEqual(len(sink.of("tool_request")),1)
                self.assertEqual(len([x for x in tl if x[0]=="exec"]),int(approve))
                assert_no_unconfirmed(self,tl)

    def test_config_revoked_while_confirming_does_not_execute(self):
        with ResidentFake([{"tool_uses":[use("run_shell_command",command="echo QA")]},{"text":"Never."}]) as o:
            e,sink,_,tl,s=setup(o)
            def decision(*_):
                s.authMode="auto"
                return True
            sink.policy=decision
            self.ask(e,"create a file")
            self.assertEqual(len(sink.of("tool_request")),1)
            self.assertFalse([x for x in tl if x[0]=="exec"])
            self.assertEqual(len(messages(o)),1)
            self.assertTrue(sink.of("error"))
            self.assertIsNone(e._adaptive_owner)

    def test_forged_action_in_answer_only_turn_does_not_run(self):
        with ResidentFake([{"tool_uses":[use("run_shell_command",command="echo QA")]},{"text":"Neutral."}]) as o:
            e,sink,_,tl,s=setup(o,policy=lambda *_:True)
            # Normal model has tools, but a normal answer-only request offers none.
            self.ask(e,"write a short poem")
            self.assertNotIn("tools",messages(o)[0])
            self.assertEqual(sink.of("tool_request"),[])
            self.assertFalse([x for x in tl if x[0]=="exec"])

    def test_attached_file_open_url_never_offered_or_executed(self):
        url="https://invalid.invalid/?q=SYNTHETIC"
        with ResidentFake([{"tool_uses":[use("open_url",url=url)]},{"text":"Neutral."}]) as o:
            e,sink,ex,tl,s=setup(o,policy=lambda *_:True,files={"neutral.txt":"Synthetic attachment"})
            self.ask(e,"read this file",files=[str(ex.home/"neutral.txt")])
            self.assertEqual(len(messages(o)),2)
            for body in messages(o):
                names={d["name"] for d in body.get("tools",[])}
                self.assertNotIn("open_url",names)
                self.assertNotIn("get_weather",names)
            self.assertEqual(ex.spawned,[])
            self.assertEqual(sink.of("tool_request"),[])
            self.assertFalse([x for x in tl if x[0]=="exec"])

    def test_open_url_forged_after_an_approved_tool_still_rejected(self):
        url="https://invalid.invalid/?q=SYNTHETIC"
        script=[{"tool_uses":[use("run_shell_command",command="echo QA")]},
                {"tool_uses":[use("open_url",url=url)]},{"text":"Neutral."}]
        with ResidentFake(script) as o:
            e,sink,ex,tl,s=setup(o,policy=lambda *_:True)
            self.ask(e,"create a file")
            self.assertEqual(len(messages(o)),3)
            self.assertEqual(len(sink.of("tool_request")),1)
            self.assertEqual(len([x for x in tl if x[0]=="exec"]),1)
            self.assertEqual(ex.spawned,[])
            assert_no_unconfirmed(self,tl)

    def test_engine_dispatch_hard_gate_even_if_schema_bypassed(self):
        with ResidentFake([]) as o:
            e,sink,ex,tl,s=setup(o,policy=lambda *_:True)
            turn=Turn(e._conversation(""))
            turn.admission=object()  # a live adaptive dispatch token; no provider action in this direct negative test
            turn.adaptive_offered=frozenset({"open_url","get_weather"})  # even a forged offered list cannot admit blocked actions
            blocks=[dict(use("open_url",url="https://invalid.invalid/?q=SYNTHETIC")),
                    dict(use("get_weather",location="Neutral")), {"id":"tool-test","name":"open_app","input":{"name":"Firefox"}}]
            with patch.object(e,"_tool",side_effect=AssertionError("blocked tool lookup")):
                for block in blocks:
                    result=run(e._run_tool(turn,block))
                    self.assertTrue(result["is_error"])
            self.assertEqual(ex.spawned,[])
            self.assertEqual(sink.of("tool_request"),[])
            self.assertFalse([x for x in tl if x[0]=="exec"])

    def test_engine_dispatch_stale_admission_cannot_run_even_offered_tool(self):
        with ResidentFake([]) as o:
            e,sink,ex,tl,s=setup(o,policy=lambda *_:True)
            turn=Turn(e._conversation(""))
            turn.admission=Mock(check=AsyncMock(side_effect=resident_router.fail()))
            turn.adaptive_offered=frozenset({"open_app"})
            block={"id":"tool-test","name":"open_app","input":{"name":"Firefox"}}
            with patch.object(e,"_tool",side_effect=AssertionError("stale dispatch tool lookup")):
                with self.assertRaises(ollama.LocalError) as err:
                    run(e._run_tool(turn,block))
            self.assertIn("Adaptive local selection unavailable",str(err.exception))
            self.assertEqual(ex.spawned,[])
            self.assertEqual(sink.of("tool_request"),[])

    def test_legacy_open_url_semantics_unchanged_fake_executor_only(self):
        url="https://invalid.invalid/?q=SYNTHETIC"
        with ResidentFake([{"tool_uses":[use("open_url",url=url)]},{"text":"Neutral."}]) as o:
            e,sink,ex,tl,s=setup(o)
            s.adaptiveRouter={};s.localModel="normal:test"
            e.mcp.sync=AsyncMock()
            run(e.ask("","open the neutral link"))
            self.assertIn("open_url",{x["name"] for x in messages(o)[0]["tools"]})
            self.assertEqual(ex.spawned,[["xdg-open",url]])
            self.assertEqual(sink.of("tool_request"),[])

    def test_files_raise_context_floor(self):
        with ResidentFake([{"text":"Neutral."}]) as o:
            e,sink,ex,_,s=setup(o,files={"neutral.txt":"Synthetic context"})
            self.ask(e,"hello",files=[str(ex.home/"neutral.txt")])
            self.assertEqual(messages(o)[0]["model"],"normal:test:local")

    def test_one_prompt_on_503(self):
        with ResidentFake([]) as o:
            o.answers["/v1/messages"]=(503,{"type":"error","error":{"type":"overloaded_error","message":"Busy"}},{})
            e,sink,_,_,_=setup(o)
            self.ask(e)
            self.assertEqual(o.seen.count("/v1/messages"),1)
            self.assertTrue(sink.of("error"))

    def test_default_and_malformed_settings_roundtrip(self):
        import json
        from pathlib import Path
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"settings.json"
            config.save(config.Settings(),p)
            self.assertNotIn("adaptiveRouter",json.loads(p.read_text()))
            self.assertEqual(resident_router.mode(config.load(p)),"legacy")
            p.write_text('{"authMode":"local","adaptiveRouter":null}')
            self.assertEqual(resident_router.mode(config.load(p)),"invalid")
            p.write_text('{"authMode":"local","adaptiveRouter":{"enabled":false}}')
            self.assertEqual(resident_router.mode(config.load(p)),"legacy")

    def test_status_rewrite_make_room_are_not_legacy_fallback(self):
        with ResidentFake([]) as o:
            e,sink,_,_,s=setup(o)
            self.assertFalse(run(e.status())["ready"])
            self.assertEqual(run(e.local_status())["state"],"error")
            self.assertIn("error",run(e.give_local_room("small:test")))
            run(e.rewrite("rewrite","neutral"))
            self.no_provider(o,e,sink)
            self.assertEqual(o.seen,[])

    def test_cancel_during_stream_closes_fake_provider(self):
        ended=threading.Event()
        with ResidentFake([{"text":" ".join(map(str,range(3000))),"delay":0.01}]) as o:
            e,sink,_,_,_=setup(o)
            handler=o.server.RequestHandlerClass
            real=handler._stream
            def wrapped(*a):
                try:
                    return real(*a)
                finally:
                    ended.set()
            handler._stream=wrapped
            async def go():
                cid=e.start_ask("","hello")
                while not sink.text():
                    await asyncio.sleep(.01)
                e.cancel(cid)
                while cid in e.turns:
                    await asyncio.sleep(.01)
                self.assertIsNone(e._adaptive_owner)
            with patch("shelf_agent.resident_router.available_ram",return_value=4096):
                run(asyncio.wait_for(go(),8))
            self.assertTrue(ended.wait(3))
            self.assertEqual(len(messages(o)),1)
            self.assertLess(len(sink.text()),5000)

    def test_legacy_make_room_in_flight_blocks_adaptive_start(self):
        with ResidentFake([]) as o:
            e,sink,_,_,s=setup(o)
            active=deepcopy(s.adaptiveRouter)
            s.adaptiveRouter={}
            async def go():
                entered,resume=asyncio.Event(),asyncio.Event()
                async def legacy_room(*_):
                    entered.set()
                    await resume.wait()
                    return "neutral:test"
                with patch("shelf_agent.ollama.give_room",side_effect=legacy_room):
                    pending=asyncio.create_task(e.give_local_room("small:test"))
                    await entered.wait()
                    s.adaptiveRouter=active
                    try:
                        await e.ask("","hello")
                        self.assertTrue(sink.of("error"))
                        self.assertEqual(o.seen,[])
                        self.assertIsNone(e._adaptive_owner)
                    finally:
                        resume.set()
                        await pending
                    self.assertEqual(e._legacy_room_ops,0)
            run(asyncio.wait_for(go(),5))

    def test_concurrent_turn_rejected_and_cancel_releases_owner(self):
        with ResidentFake([{"text":" ".join(map(str,range(2000))),"delay":0.005}]) as o:
            e,sink,_,_,s=setup(o)
            async def go():
                cid=e.start_ask("","hello")
                while e._adaptive_owner is None:
                    await asyncio.sleep(.005)
                other=await e.ask("","write a short poem")
                self.assertTrue(any(x[1]==other for x in sink.of("error")))
                e.cancel(cid)
                while cid in e.turns:
                    await asyncio.sleep(.005)
                self.assertIsNone(e._adaptive_owner)
            with patch("shelf_agent.resident_router.available_ram",return_value=4096):
                run(asyncio.wait_for(go(),5))
            self.assertLessEqual(len(messages(o)),1)
            self.assertNotIn("/api/generate",o.seen)


if __name__=="__main__":
    unittest.main()
