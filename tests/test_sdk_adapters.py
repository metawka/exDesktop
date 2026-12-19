import json
import sys
import types
import unittest
from pathlib import Path

sdk = Path(__file__).resolve().parents[1] / "Telegram/SourceFiles/exd/python"
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(sdk))
native = types.ModuleType("_extera")
sys.modules["_extera"] = native
import _compat
_compat.install()
import base_plugin
import extera_host as host
import exd_java as java
import exd_java_more as spans
import exd_java_more2 as bridge
import tgnet_bridge
import android_views as views
import exd_java_more5 as components
import tl_runtime


class AdapterTest(unittest.TestCase):
    def setUp(self):
        self.plugin = base_plugin.BasePlugin()
        self.plugin.id = self.plugin._extera_plugin_id = "test_adapter"
        host._records[self.plugin.id] = types.SimpleNamespace(instance=self.plugin, id=self.plugin.id)
        self.addCleanup(host._records.pop, self.plugin.id)
        native.set_ui_hooks = lambda raw: setattr(self, "kinds", json.loads(raw))
        self.message = {"id": 808, "dialog_id": 700, "text": "Hello"}

    def hook(self, cls, method, **callbacks):
        registration = self.plugin._exd_virtual_hook(cls, method, types.SimpleNamespace(**callbacks), 50)
        self.assertIsNotNone(registration)
        return registration

    def dispatch(self, kind, text="Hello"):
        return host._ui_hook(dict(kind=kind, message=self.message, text=text, dialog_id=700))

    def test_menu_media(self):
        from unittest.mock import patch
        seen = []
        payload = dict(self.message, media={"type": "audio", "file_name": "track.mp3",
                                             "duration_ms": 2500, "document_id": 99})
        self.plugin._extera_menu_callbacks = {"music": seen.append}
        with patch.dict(host._menu_items, music=(self.plugin.id, {})), patch.object(
                native, "message_info", create=True, return_value=json.dumps(payload)) as lookup:
            source = {"peer": 700, "message_id": 808, "message_text": "caption"}
            host._menu_click({"id": "music", "context": source})
            lookup.assert_called_once_with(700, 808)
            obj = seen.pop()["message"]
            self.assertTrue(obj.isMusic())
            self.assertEqual(obj.getDocumentName(), "track.mp3")
            self.assertEqual(obj.getDocument().id, 99)
            self.assertEqual(obj.getDuration(), 2.5)
            with patch.object(host, "_exd_perm", create=True, return_value=False):
                host._menu_click({"id": "music", "context": source})
                self.assertEqual(seen.pop()["message"].messageOwner.message, "caption")
            host._menu_click({"id": "music", "context": {"message": payload, "account": 2}})
            obj = seen.pop()["message"]
            self.assertTrue(obj.isMusic())
            self.assertEqual(obj.currentAccount, 2)
            self.assertEqual(lookup.call_count, 1)
            lookup.return_value = json.dumps(dict(payload, dialog_id=701))
            host._menu_click({"id": "music", "context": source})
            self.assertIsNone(seen.pop()["message"].getDocument())

    def test_probe_records_actual_callback(self):
        from unittest.mock import patch
        from sdk_corpus import exd_corpus as probe
        def callback(ctx):
            self.assertEqual(ctx["message"].getId(), 1)
            raise ValueError("callback failed")
        self.plugin._extera_menu_callbacks = {"broken": callback}
        menu = base_plugin.MenuItemData(base_plugin.MenuItemType.MESSAGE_CONTEXT_MENU, "item", callback)
        with patch.object(probe, "_host", host), patch.dict(
                host._menu_items, broken=(self.plugin.id, menu)), patch.object(host, "log"):
            stats = probe._exercise(host._records[self.plugin.id])["menu:broken"]
            self.assertEqual(stats["called"], 1)
            self.assertEqual(stats["errors"], 1)
            self.assertIn("callback failed", stats["why"][0])
            self.assertIs(self.plugin._extera_menu_callbacks["broken"], callback)

    def test_sdk_probe(self):
        from unittest.mock import patch
        from sdk_corpus import exd_corpus as probe
        msg = java.message_object(self.message)
        with patch.dict(probe._owner_cache, {self.test_sdk_probe.__code__.co_filename: self.plugin.id}), (
                patch.object(probe, "_sdk_sources", {java.__file__})), patch.object(probe, "_sdk_calls", {}):
            previous = sys.gettrace()
            try:
                sys.settrace(probe._tracer)
                msg.getId()
                msg.getDocument()
                try:
                    java.Bundle().getInt([])
                except TypeError:
                    pass
            finally:
                sys.settrace(previous)
            self.assertEqual(probe._sdk_calls["exd_java.MessageObject.getId"]["calls"], 1)
            self.assertEqual(probe._sdk_calls["exd_java.MessageObject.getDocument"]["none"], 1)
            self.assertEqual(probe._sdk_calls["exd_java.Bundle.getInt"]["exception"], 1)

    def test_fragment_arguments(self):
        args = tgnet_bridge.ChatActivity(-123).getArguments()
        self.assertEqual(args.getLong("chat_id"), 123)
        self.assertEqual(args.getInt("missing"), 0)
        self.assertIs(args.getBoolean("missing"), False)
        args.putBoolean("preview", True)
        self.assertIs(args.getBoolean("preview"), True)
        self.assertEqual(args.getString("preview", "fallback"), "fallback")

    def test_native_touch_hook(self):
        import exd_view_ext as events
        from unittest.mock import patch
        button = views.TextView()
        clicks, touches, ops = [], [], []
        button.setOnClickListener(lambda v: clicks.append(v))
        button._live = True
        self.addCleanup(setattr, button, "_live", False)
        def intercept(param):
            event = java.MotionEvent.obtain(param.args[0])
            touches.append((event.getAction(), event.getDownTime(), event.getRawX()))
            if event.getAction() == 2:
                param.setResult(True)
        with patch.object(views, "_send_update", ops.append), patch.object(
                button, "getDrawingTime", side_effect=[101, 110, 115]):
            key = java.hook_shim(views.TextView, "dispatchTouchEvent", self.plugin.id,
                                 types.SimpleNamespace(before_hooked_method=intercept))
            self.addCleanup(java.unhook_shim, key)
            self.assertTrue(ops[-1]["value"])
            for action in (0, 2, 1):
                result = events.dispatch_event(dict(kind="touch", id=button._id, action=action, raw_x=30))
                self.assertEqual(result, action == 2)
            self.assertFalse(clicks)
            views.dispatch_click(button._id)
            self.assertEqual(clicks, [button])
            self.assertEqual(touches, [(0, 101, 30), (2, 101, 30), (1, 101, 30)])
            java.unhook_shim(key)
            self.assertFalse(ops[-1]["value"])
            self.assertNotIn("dispatchTouchEvent", vars(views.TextView))

    def test_layout_dispatch(self):
        import exd_view_ext as events
        from unittest.mock import patch
        changes, sizes = [], []
        class Panel(views.FrameLayout):
            def onSizeChanged(self, w, h, old_w, old_h):
                sizes.append((w, h, old_w, old_h))
                super().onSizeChanged(w, h, old_w, old_h)
        panel = Panel()
        self.assertTrue(views._node(panel)["state"]["layout_watch"])
        panel.addOnLayoutChangeListener(lambda view, *args: changes.append(args))
        panel._live = True
        self.addCleanup(setattr, panel, "_live", False)
        with patch.object(native, "view_geometry", create=True, side_effect=[
                "2,3,100,40,10,11", "5,6,100,40,13,14", "5,6,125,40,13,14"]):
            for _ in range(3):
                self.assertTrue(events.dispatch_event(dict(kind="layout", id=panel._id)))
        self.assertEqual(sizes, [(100, 40, 0, 0), (125, 40, 100, 40)])
        self.assertEqual(changes[1], (5, 6, 105, 46, 2, 3, 102, 43))
        self.assertEqual(panel.getMeasuredWidth(), 125)
        self.assertEqual(panel.getRight(), 130)

    def test_named_queue(self):
        import client_utils as client
        import threading
        import exd_android
        done, started, release = threading.Event(), threading.Event(), threading.Event()
        results = []
        self.addCleanup(exd_android._clear_queues, self.plugin.id)
        self.addCleanup(release.set)
        with host._plugin_context(self.plugin.id), client.hook_scope(3):
            def block():
                started.set()
                release.wait(2)
                results.append("first")
            queue = client.run_on_queue(block)
            self.assertTrue(started.wait(2))
            self.assertIs(queue, java.Utilities.pluginsQueue)
            self.assertIs(queue, client.get_queue_by_name())
            self.assertTrue(queue.isAlive())
            self.assertEqual(host.current_plugin_id(), self.plugin.id)
            cancelled = java.Runnable(lambda: results.append("cancelled"))
            queue.postRunnable(cancelled)
            queue.cancelRunnable(cancelled)
            client.run_on_queue(lambda: results.append("later"), queue=queue, delay_ms=60)
            def save():
                results.append((host.current_plugin_id(), client.get_hook_account()))
            queue.postRunnable(java.Runnable(save))
            queue.postRunnable(done.set, 110)
            self.assertFalse(done.wait(0.15))
            release.set()
            self.assertTrue(done.wait(2))
            self.assertEqual(results, ["first", (self.plugin.id, 3), "later"])
            self.assertFalse(queue.postRunnable(None))
        self.assertIsNone(host.current_plugin_id())

    def test_queue_isolation(self):
        import client_utils as client
        import threading
        import exd_android
        queue = client.get_queue_by_name("isolated")
        got, wrong = threading.Event(), threading.Event()
        self.addCleanup(exd_android._clear_queues, "other")
        with host._plugin_context(self.plugin.id):
            queue.postRunnable(wrong.set, 80)
            queue.cleanupQueue()
            queue.postRunnable(wrong.set, 80)
        with host._plugin_context("other"):
            queue.postRunnable(got.set, 150)
            host._clear_plugin(self.plugin.id)
            self.assertTrue(got.wait(2))
            self.assertFalse(wrong.is_set())
        with host._plugin_context(self.plugin.id):
            self.assertFalse(queue.isAlive())
        first = bridge.MessagesStorage.getInstance(1).getStorageQueue()
        self.assertIs(first, bridge.MessagesStorage.getInstance(1).getStorageQueue())
        self.assertIsNot(first, bridge.MessagesStorage.getInstance(2).getStorageQueue())

    def test_activity_intent(self):
        import android_utils
        activity = android_utils.get_activity()
        self.assertIs(activity, tgnet_bridge.ChatActivity(42).getParentActivity())
        self.assertIs(activity.getApplicationContext(), android_utils.get_context())
        self.assertIs(activity.getActionBarLayout(), tgnet_bridge.navigation)
        self.assertEqual(activity.getClass().getName(), "org.telegram.ui.LaunchActivity")
        seen = []
        def inspect_intent(param):
            intent = param.thisObject.getIntent()
            seen.append((intent is param.args[0], intent.getAction(), intent.getDataString()))
            param.setResult(True)
        self.hook("LaunchActivity", "handleIntent", before_hooked_method=inspect_intent)
        url = "tg://resolve?domain=telegram"
        self.assertTrue(host._event(dict(type="intent", before=True, context={"url": url})))
        self.assertEqual(seen, [(True, _compat._Intent.ACTION_VIEW, url)])
        self.assertIsNone(activity.getIntent().getDataString())

    def test_intent_copy(self):
        intent = _compat._Intent("pick").setType("image/*").setFlags(1).addFlags(4)
        intent.addCategory("open").putExtra("multiple", True).putExtra("limit", 10)
        copy = _compat._Intent(intent)
        intent.removeExtra("multiple")
        intent.removeCategory("open")
        self.assertTrue(copy.hasCategory("open"))
        self.assertEqual(copy.getCategories().toArray(), ["open"])
        self.assertEqual(copy.getFlags(), 5)
        self.assertEqual(copy.getType(), "image/*")
        self.assertTrue(copy.getBooleanExtra("multiple", False))
        self.assertEqual(copy.getIntExtra("limit", 0), 10)
        self.assertFalse(intent.hasExtra("multiple"))
        self.assertEqual(copy.getExtras().getLong("limit"), 10)

    def test_registration_identity(self):
        seen = []
        handler = types.SimpleNamespace(before_hooked_method=lambda p: seen.append(p.method.getName()))
        first = self.plugin._exd_virtual_hook("ChatActivity", "onFragmentCreate", handler, 20)
        second = self.plugin._exd_virtual_hook("ChatActivity", "onResume", handler, 80)
        chat = tgnet_bridge.ChatActivity(77)
        host._fragment_event("chat_open", chat, "onFragmentCreate")
        host._fragment_event("chat_open", chat, "onResume")
        self.assertEqual(seen, ["onFragmentCreate", "onResume"])
        first.unhook()
        host._fragment_event("chat_open", chat, "onResume")
        self.assertEqual(len(seen), 3)
        second.unhook()
        self.assertIsNone(self.plugin._exd_virtual_hook("OtherClass", "getChatSubtitle", handler, 20))

    def test_header_reflection(self):
        from unittest.mock import patch
        chat = tgnet_bridge.ChatActivity(700)
        field = java.ShimField(type(chat), "avatarContainer")
        header = field.get(chat)
        self.assertIs(header.parentFragment, chat)
        self.assertIs(header, chat.animatedAvatarContainer)
        def update(p):
            p.thisObject.getSubtitleTextView().setText(p.thisObject.titleTextView.getText() + " / active")
        self.hook("ChatAvatarContainer", "updateSubtitle", after_hooked_method=update)
        with patch.object(tgnet_bridge.navigation, "chat", chat):
            self.dispatch("chat_title", "Sample")
            self.assertEqual(self.dispatch("chat_subtitle"), "Sample / active")
            self.assertEqual(header.getChatSubtitle(), "Sample / active")
            self.assertIsNot(host._chat_for_event(701).avatarContainer, header)

    def test_send_subscription_priority(self):
        self.addCleanup(host.remove_send_hook, self.plugin.id)
        calls = []
        self.plugin.on_send_message_hook = lambda *a: calls.append("normal")
        handler = types.SimpleNamespace(before_hooked_method=lambda p: calls.append("virtual"))
        self.plugin.add_on_send_message_hook(30)
        first = self.plugin._exd_virtual_hook("SendMessagesHelper", "sendMessage", handler, 80)
        second = self.plugin._exd_virtual_hook("SendMessagesHelper", "sendMessage", handler, 10)
        self.assertEqual(host._send_hooks[self.plugin.id], 80)
        first.unhook()
        self.assertEqual(host._send_hooks[self.plugin.id], 30)
        self.plugin.remove_on_send_message_hook()
        self.assertEqual(host._send_hooks[self.plugin.id], 10)
        host._send_hook(dict(peer=700, text="example"))
        self.assertEqual(calls, ["virtual"])
        second.unhook()
        self.assertNotIn(self.plugin.id, host._send_hooks)

    def test_settings(self):
        opened = []
        native.open_plugin_settings = opened.append
        controller = base_plugin.PluginsController
        controller.openPluginSettings("one")
        controller.getInstance().openPluginSettings("two")
        self.assertEqual(opened, ["one", "two"])

    def test_map_view(self):
        table = java.HashMap({"a": 1})
        values = table.values()
        table.put("b", 2)
        self.assertEqual(values.toArray(), [1, 2])
        self.assertTrue(values.remove(1))
        self.assertNotIn("a", table)
        self.assertEqual(values.toArray([0, 0]), [2, None])

    def test_utf16_spans(self):
        text = spans.SpannableStringBuilder("A\U0001f600B")
        bold = spans.StyleSpan(1)
        text.setSpan(bold, 1, 3, 33)
        self.assertEqual(str(text.subSequence(1, 3)), "\U0001f600")
        self.assertEqual(text.getSpans(3, 4, spans.StyleSpan), [])
        self.assertEqual(text.getSpans(0, 4, spans.UnderlineSpan), [])
        text.insert(1, "X").append("YZ", 0, 1)
        self.assertEqual(str(text), "AX\U0001f600BY")
        self.assertEqual(spans.text_entities(text), [{"offset": 2, "length": 2, "type": "bold"}])
        text.delete(2, 4)
        self.assertEqual(str(text), "AXBY")
        self.assertEqual(spans.text_entities(text), [])

    def test_dialog(self):
        opened, closed, events = [], [], []
        native.views_show_sheet = lambda data: opened.append(json.loads(data))
        native.views_dismiss_sheet = closed.append
        native.run_on_main = lambda fn, delay: fn()
        dialog = components.Dialog()
        window = dialog.getWindow()
        window.setLayout(300, 250)
        window.setGravity(17)
        self.assertTrue(dialog.requestWindowFeature(1))
        dialog.setTitle("Title")
        label = views.TextView()
        token = label._id
        label.setId(2001)
        dialog.setContentView(label)
        self.assertIs(dialog.findViewById(2001), label)
        self.assertEqual(label._id, token)
        self.assertEqual(dialog.getWindow().getAttributes().width, 300)
        dialog.setOnShowListener(lambda *_: events.append("show"))
        dialog.setOnCancelListener(lambda *_: events.append("cancel"))
        dialog.setOnDismissListener(lambda *_: events.append("dismiss"))
        dialog.show()
        dialog.show()
        self.assertEqual(len(opened), 1)
        self.assertEqual(opened[0]["title"], "")
        dialog.cancel()
        views.handle_sheet_closed(closed[0])
        self.assertFalse(dialog.isShowing())
        self.assertEqual(events, ["show", "cancel", "dismiss"])
        dialog.show()
        views.handle_sheet_closed(opened[-1]["id"])
        self.assertFalse(dialog.isShowing())
        self.assertEqual(events[-2:], ["show", "dismiss"])

    def test_progress(self):
        updates = []
        native.views_show_sheet = lambda data: None
        native.views_update = lambda data: updates.append(json.loads(data))
        dialog = components.ProgressDialog()
        dialog.setProgressStyle(dialog.STYLE_HORIZONTAL)
        dialog.setMax(30)
        dialog.setProgress(22)
        dialog.show()
        dialog.incrementProgressBy(12)
        self.assertTrue(any(op["op"] == "progress" and op["value"] == 30 for op in updates))
        dialog.setIndeterminate(True)
        self.assertTrue(dialog._bar.isIndeterminate())
        views.handle_sheet_closed(dialog._handle._sheet_id)

    def test_clipboard(self):
        self.hook("ChatActivity", "getMessageContent", after_hooked_method=lambda p: p.setResult("from chat"))
        seen = []
        def modify(p):
            seen.append((p.thisObject, list(p.args)))
            p.args[0] = p.args[0].upper()
        self.hook("AndroidUtilities", "addToClipboard", before_hooked_method=modify)
        self.assertEqual(self.kinds, ["copy_text"])
        self.assertEqual(self.dispatch("copy_text"), "FROM CHAT")
        self.assertEqual(seen, [(None, ["from chat"])])

    def test_subtitle(self):
        def change(p):
            p.setResult(str(p.getResult()) + str(p.thisObject.getDialogId()))
        self.hook("ChatAvatarContainer", "getChatSubtitle", after_hooked_method=change)
        self.assertEqual(self.dispatch("chat_subtitle"), "Hello700")

    def test_caption(self):
        self.message["media"] = {"type": "photo"}
        def modify(p):
            p.thisObject.caption = p.thisObject.caption + "!"
        self.hook("MessageObject", "generateCaption", after_hooked_method=modify)
        self.assertEqual(self.dispatch("message_text"), "Hello!")

    def test_voice_quote(self):
        def change(p):
            result = spans.SpannableStringBuilder(p.getResult())
            quote = tl_runtime.lookup("TL_messageEntityBlockquote")()
            quote.offset, quote.length, quote.collapsed = 0, result.length(), True
            java.MessageObject.addEntitiesToText(result, [quote])
            p.setResult(result)
        self.hook("MessageObject", "getVoiceTranscription", after_hooked_method=change)
        self.assertEqual(self.kinds, ["voice_text"])
        self.assertEqual(self.dispatch("voice_text", "A\U0001f600"), {
            "text": "A\U0001f600", "entities": [
                {"offset": 0, "length": 3, "type": "blockquote", "collapsed": True}]})

    def test_voice_accounts(self):
        msg = java.message_object(self.message, 2)
        msg.messageOwner.voiceTranscriptionOpen = True
        storage = bridge.MessagesStorage.getInstance(2)
        storage.updateMessageVoiceTranscription(700, 808, "testing", msg.messageOwner)
        self.assertTrue(java.message_object(self.message, 2).isVoiceTranscriptionOpen())
        self.assertEqual(java.message_object(self.message, 2).getVoiceTranscription(), "testing")
        self.assertIsNone(java.message_object(self.message, 1).getVoiceTranscription())

    def test_fragment_lifecycle(self):
        previous = tgnet_bridge.navigation
        self.addCleanup(setattr, tgnet_bridge, "navigation", previous)
        nav = tgnet_bridge.navigation = tgnet_bridge.ActionBarLayout()
        chat = tgnet_bridge.ChatActivity
        self.assertEqual(chat.class_.getName(), "org.telegram.ui.ChatActivity")
        self.assertEqual(chat.getClass(), chat.class_)
        events = []
        def track(p):
            events.append((p.method.getName(), p.thisObject, p.getResult()))
        for name in ("onResume", "onFragmentDestroy", "onPause", "createView", "onFragmentCreate"):
            member = chat.class_.getDeclaredMethod(name)
            self.assertIsInstance(member, java.ShimMethod)
            self.plugin.hook_method(member, after=track)
        host._screen_event(dict(screen="chat", dialog_id=-25))
        first = nav.getLastFragment()
        self.assertEqual(first.getArguments().getLong("chat_id"), 25)
        self.assertEqual(first.getParentLayout().getFragmentStack().size(), 2)
        self.assertIs(first.getFragmentView(), events[1][2])
        self.assertIsNotNone(first.getFragmentView())
        host._screen_event(dict(screen="chat", dialog_id=-25))
        host._screen_event(dict(screen="profile", dialog_id=45))
        self.assertTrue(first.isPaused())
        self.assertIs(nav.getPreviousFragment(), first)
        host._screen_event(dict(screen="chat", dialog_id=-25))
        self.assertFalse(first.isPaused())
        host._screen_event(dict(screen="chat", dialog_id=0))
        self.assertTrue(first.isFinished())
        self.assertTrue(all(event[1] is first for event in events))
        self.assertEqual([event[0] for event in events], [
            "onFragmentCreate", "createView", "onResume", "onPause",
            "onResume", "onPause", "onFragmentDestroy"])


if __name__ == "__main__":
    unittest.main()
