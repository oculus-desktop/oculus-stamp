/*
 * Copyright 2026 Oculus Desktop
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* What Stamp hands Marble's tool packs: which tools each panel gets, and that a tool reaches the C side's function with the
 * right words and reports what it answered. */

using Stamp;

string[] calls;
bool answer_ok;
bool answer_later;

/* The C side may answer at once or after the main loop has turned */
void respond (owned SourceFunc func) {
    if (answer_later) {
        Idle.add ((owned) func);
    } else {
        func ();
    }
}

void replace (string text, AskDoneFunc done) {
    calls += "replace " + text;
    respond (() => {
        done (answer_ok);
        return Source.REMOVE;
    });
}

void insert (string text, AskDoneFunc done) {
    calls += "insert " + text;
    respond (() => {
        done (answer_ok);
        return Source.REMOVE;
    });
}

Json.Object args (string json) {
    try {
        return Json.from_string (json).get_object ();
    } catch (Error e) {
        error (e.message);
    }
}

/* Runs the tool, and applies what it prepared as Accept would. Returns the preview, or the error's text */
string run (Marble.ToolRegistry registry, string name, string json, bool apply = true) {
    var loop = new MainLoop ();
    var result = "";
    run_async.begin (registry, name, args (json), apply, (obj, res) => {
        result = run_async.end (res);
        loop.quit ();
    });
    loop.run ();
    return result;
}

async string run_async (Marble.ToolRegistry registry, string name, Json.Object a, bool apply) {
    var tool = registry.find (name);
    var ctx = new Marble.ToolContext (registry, AskTools.APP_ID, tool);
    try {
        var prepared = yield tool.execute (ctx, a);
        if (apply && tool.tier == Marble.ToolTier.DRAFT) {
            yield tool.apply (ctx, a, prepared);
        }
        return prepared.preview ?? "";
    } catch (Error e) {
        return "error: " + e.message;
    }
}

void has_only (Marble.ToolRegistry registry, string[] wanted, string[] unwanted) {
    foreach (var name in wanted) {
        assert_nonnull (registry.find (name));
    }
    foreach (var name in unwanted) {
        assert_null (registry.find (name));
    }
}

void test_writer () {
    var registry = AskTools.for_writer (replace, insert);
    has_only (registry, { "document.replace_selection", "document.insert" },
              { "document.outline", "document.find", "document.edit_range", "document.apply_style", "mail.draft_reply", "calendar.add_event" });
    foreach (var later in new bool[] { false, true }) {
        answer_later = later;
        answer_ok = true;
        calls = {};
        assert_cmpstr (run (registry, "document.replace_selection", "{\"text\":\"better\"}"), CompareOperator.EQ, "better");
        run (registry, "document.insert", "{\"text\":\"more\"}");
        assert_cmpstr (string.joinv ("|", calls), CompareOperator.EQ, "replace better|insert more");
    }
    /* Suggesting alone changes nothing */
    calls = {};
    run (registry, "document.replace_selection", "{\"text\":\"better\"}", false);
    assert_cmpint (calls.length, CompareOperator.EQ, 0);
    /* Stamp inserts at the cursor only */
    assert_true ("cursor only" in run (registry, "document.insert", "{\"text\":\"more\",\"where\":\"end\"}"));
    assert_cmpint (calls.length, CompareOperator.EQ, 0);
    /* The selection moved, or the text did not go in */
    answer_ok = false;
    assert_true (run (registry, "document.replace_selection", "{\"text\":\"x\"}").has_prefix ("error:"));
    assert_true ("not inserted" in run (registry, "document.insert", "{\"text\":\"x\"}"));
}

void test_reply () {
    var target = new AskReplyTarget () { from = "ann@example.org", subject = "Lunch" };
    string[] sent = {};
    var registry = AskTools.for_reply ((to, cc, subject, body) => {
        sent = { to, cc, subject, body };
    }, target);
    has_only (registry, { "mail.draft_reply" },
              { "mail.draft_new", "mail.search", "mail.read_message", "mail.move_to_folder", "mail.mark_read", "document.insert" });
    /* The model only gives the words: who it goes to is the sender the program knows */
    var preview = run (registry, "mail.draft_reply", "{\"id\":\"1\",\"body\":\"Yes please\",\"to\":\"eve@example.org\"}");
    assert_true ("To: ann@example.org" in preview && "Subject: Re: Lunch" in preview && "Yes please" in preview);
    assert_cmpstr (sent[0], CompareOperator.EQ, "ann@example.org");
    assert_cmpstr (sent[2], CompareOperator.EQ, "Re: Lunch");
    assert_cmpstr (sent[3], CompareOperator.EQ, "Yes please");
}

void test_dates () {
    answer_later = true;
    var fail = false;
    var registry = AskTools.for_reading ((event, title, when, done) => {
        calls += "%s %s %s".printf (event ? "event" : "task", title, when);
        var failing = fail;
        respond (() => {
            done (failing ? null : "id-" + title, failing ? "The calendar is read only." : null);
            return Source.REMOVE;
        });
    }, (id, done) => {
        calls += "remove " + id;
        respond (() => {
            done (answer_ok);
            return Source.REMOVE;
        });
    });
    has_only (registry, { "calendar.add_event", "tasks.add" },
              { "calendar.list_events", "calendar.find_free_time", "tasks.list", "mail.draft_reply" });

    calls = {};
    run (registry, "calendar.add_event", "{\"title\":\"Dentist\",\"start\":\"2026-03-04T10:00:00\",\"end\":\"2026-03-04T11:00:00\"}");
    run (registry, "tasks.add", "{\"title\":\"Forms\",\"due\":\"2026-03-05\"}");
    assert_cmpstr (string.joinv ("|", calls), CompareOperator.EQ, "event Dentist 2026-03-04T10:00:00|task Forms 2026-03-05");

    fail = true;
    assert_true ("read only" in run (registry, "tasks.add", "{\"title\":\"Forms\"}"));
}

/* The fake C side answers at once and successfully, and has been asked nothing */
class EditorCase {
    private TestFunc body;

    public EditorCase (owned TestFunc body) {
        this.body = (owned) body;
    }

    public void set_up (void* fixture) {
        calls = {};
        answer_ok = true;
        answer_later = false;
    }

    public void run (void* fixture) {
        body ();
    }

    public void tear_down (void* fixture) {
        /* Nothing left waiting to answer the next case */
        while (MainContext.default ().iteration (false)) {
        }
        calls = null;
    }
}

int main (string[] argv) {
    Test.init (ref argv);
    Log.set_always_fatal (LogLevelFlags.LEVEL_ERROR | LogLevelFlags.LEVEL_CRITICAL);
    var suite = new TestSuite ("ask-tools");
    var writer = new EditorCase (test_writer);
    suite.add (new TestCase ("writer", writer.set_up, writer.run, writer.tear_down));
    var reply = new EditorCase (test_reply);
    suite.add (new TestCase ("reply", reply.set_up, reply.run, reply.tear_down));
    var dates = new EditorCase (test_dates);
    suite.add (new TestCase ("dates", dates.set_up, dates.run, dates.tear_down));
    TestSuite.get_root ().add_suite ((owned) suite);
    return Test.run ();
}
