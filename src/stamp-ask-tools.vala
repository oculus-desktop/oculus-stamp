/*
 * Copyright 2026 Oculus Desktop
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* What Stamp gives Marble's shared tool packs (ADR 0041): the composer's message, the reply composer and the default calendar
 * and task list. Stamp is written in C, so the packs and the providers they ask for are put together here and the C side hands
 * in plain functions.
 *
 * Nothing in this file reacts to model output. Marble's ToolRunner calls a provider only after its policy allows the call, and
 * a draft's apply step only after the person pressed the card's Accept with a real click or key. Stamp adds no tools of its own:
 * every tool is one of Marble's packs, with only the tools Stamp can do. */

namespace Stamp {

public delegate void AskDoneFunc (bool ok);
/* Puts text in the message being written; says whether it did */
public delegate void AskTextFunc (string text, AskDoneFunc done);
/* Opens the compose window for a reply, addressed as an ordinary reply; the person reads and sends it themselves */
public delegate void AskComposeFunc (string to, string cc, string subject, string body);
public delegate void AskAddDoneFunc (string? id, string? message);
/* Adds an event (a task when event is false) at the given ISO 8601 date or time ("" for none) */
public delegate void AskAddFunc (bool event, string title, string when, AskAddDoneFunc done);
/* Takes back what AskAddFunc added */
public delegate void AskRemoveFunc (string id, AskDoneFunc done);

class WriterProvider : Object, Marble.DocumentProvider {
    private AskTextFunc replace_func;
    private AskTextFunc insert_func;

    public WriterProvider (owned AskTextFunc replace, owned AskTextFunc insert) {
        replace_func = (owned) replace;
        insert_func = (owned) insert;
    }

    private async bool run (AskTextFunc func, string text) {
        bool ok = false;
        bool finished = false;
        bool waiting = false;
        func (text, (r) => {
            ok = r;
            finished = true;
            if (waiting) run.callback ();
        });
        if (!finished) {
            waiting = true;
            yield;
        }
        return ok;
    }

    /* False when the selection changed since the question (the card says so): the text is not put somewhere else */
    public async bool replace_selection (string text) throws Error {
        return yield run (replace_func, text);
    }

    public async void insert (string text, string where) throws Error {
        if (where != "cursor") throw new Marble.ToolError.FAILED ("Stamp inserts at the cursor only.");
        if (!(yield run (insert_func, text))) throw new Marble.ToolError.FAILED ("The text was not inserted.");
    }

    public async string outline () throws Error {
        throw new Marble.ToolError.FAILED ("Stamp has no outline for a message.");
    }
    public async string find (string query) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp does not search a message.");
    }
    public async void edit_range (int start, int end, string text) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp does not edit by offsets.");
    }
    public async void apply_style (string style) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp applies no styles from Ask.");
    }
    public async string run_command (string command, string arguments) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp has no engine commands for tools.");
    }
    public async void undo () throws Error {
        throw new Marble.ToolError.FAILED ("Stamp takes back a suggestion with the editor's own undo.");
    }
}

/* Who the message being answered is from and what it is about, as the program knows it from the headers (the reader sets it
 * when the person asks). The reply card shows it, and a reply is only ever addressed to that sender. */
public class AskReplyTarget : Object {
    public string from { get; set; default = ""; }
    public string subject { get; set; default = ""; }
    public string[] known { get; set; default = {}; }
}

class ReplyProvider : Object, Marble.MailProvider {
    private AskComposeFunc compose_func;
    private AskReplyTarget target;

    public ReplyProvider (owned AskComposeFunc compose, AskReplyTarget target) {
        compose_func = (owned) compose;
        this.target = target;
    }

    /* Only for the reply card: the message in view, whatever id the model gave */
    public async Marble.MailMessage read_message (string id) throws Error {
        var m = new Marble.MailMessage ();
        m.id = id;
        m.from = target.from;
        m.subject = target.subject;
        m.addresses = target.known;
        return m;
    }

    public async void open_compose (string to, string cc, string subject, string body, string? reply_to_id) throws Error {
        compose_func (to, cc, subject, body);
    }

    public async GenericArray<Marble.MailSummary> search (string query, int limit) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp gives no mail search to tools.");
    }
    public async GenericArray<Marble.MailMessage> read_thread (string id) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp gives no mail reading to tools.");
    }
    public async void set_label (string id, string label, bool on) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp does not label mail from Ask.");
    }
    public async void set_read (string id, bool read) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp does not mark mail from Ask.");
    }
    public async string move_to_folder (string id, string folder) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp does not move mail from Ask.");
    }
}

class DatesProvider : Object, Marble.CalendarProvider {
    private AskAddFunc add_func;
    private AskRemoveFunc remove_func;

    public DatesProvider (owned AskAddFunc add, owned AskRemoveFunc remove) {
        add_func = (owned) add;
        remove_func = (owned) remove;
    }

    private async string add (bool event, string title, string when) throws Error {
        string? id = null;
        string? message = null;
        bool finished = false;
        bool waiting = false;
        add_func (event, title, when, (i, m) => {
            id = i;
            message = m;
            finished = true;
            if (waiting) add.callback ();
        });
        if (!finished) {
            waiting = true;
            yield;
        }
        if (id == null) throw new Marble.ToolError.FAILED (message ?? "It was not added.");
        return id;
    }

    public async string add_event (string title, string start, string end, string calendar) throws Error {
        return yield add (true, title, start);
    }

    public async string add_task (string title, string due) throws Error {
        return yield add (false, title, due);
    }

    public async void remove_item (string id) throws Error {
        bool ok = false;
        bool finished = false;
        bool waiting = false;
        remove_func (id, (r) => {
            ok = r;
            finished = true;
            if (waiting) remove_item.callback ();
        });
        if (!finished) {
            waiting = true;
            yield;
        }
        if (!ok) throw new Marble.ToolError.FAILED ("It could not be taken back.");
    }

    public async string list_events (string from, string to) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp gives no calendar reading to tools.");
    }
    public async string find_free_time (int minutes, string from, string to) throws Error {
        throw new Marble.ToolError.FAILED ("Stamp gives no calendar reading to tools.");
    }
    public async string list_tasks () throws Error {
        throw new Marble.ToolError.FAILED ("Stamp gives no task reading to tools.");
    }
}

public class AskTools : Object {
    public const string APP_ID = "com.oculusdesktop.stamp";

    private static void check (Error? e) {
        if (e != null) critical ("Ask tools: %s", e.message);
    }

    /* The composer: the model suggests text for the selection, or to go in the message; the card puts it there on Accept */
    public static Marble.ToolRegistry for_writer (owned AskTextFunc replace, owned AskTextFunc insert) {
        var registry = new Marble.ToolRegistry ();
        var provider = new WriterProvider ((owned) replace, (owned) insert);
        registry.provide ("document.write", provider);
        try {
            registry.add_pack (new Marble.CorePack ());
            registry.add_pack (new Marble.DocumentPack () {
                exclude = { "document.outline", "document.find", "document.edit_range", "document.apply_style" }
            });
        } catch (Error e) {
            check (e);
        }
        return registry;
    }

    /* Reading a conversation or message: what the panel hands over is all there is to read. The model may suggest dates and
     * tasks; each one is a card the person allows or turns down, and undoes. */
    public static Marble.ToolRegistry for_reading (owned AskAddFunc add, owned AskRemoveFunc remove) {
        var registry = new Marble.ToolRegistry ();
        var provider = new DatesProvider ((owned) add, (owned) remove);
        registry.provide ("calendar.write", provider);
        registry.provide ("tasks.write", provider);
        try {
            registry.add_pack (new Marble.CorePack ());
            registry.add_pack (new Marble.CalendarPack () { exclude = { "calendar.list_events", "calendar.find_free_time", "tasks.list" } });
        } catch (Error e) {
            check (e);
        }
        return registry;
    }

    /* A reply: the model drafts it, and Accept opens it in the compose window. Nothing is sent. */
    public static Marble.ToolRegistry for_reply (owned AskComposeFunc compose, AskReplyTarget target) {
        var registry = new Marble.ToolRegistry ();
        var provider = new ReplyProvider ((owned) compose, target);
        registry.provide ("mail.write", provider);
        registry.provide ("mail.read", provider);
        try {
            registry.add_pack (new Marble.CorePack ());
            registry.add_pack (new Marble.MailPack () {
                exclude = { "mail.search", "mail.read_message", "mail.read_thread", "mail.draft_new", "mail.list_folders", "mail.label", "mail.mark_read", "mail.move_to_folder" }
            });
        } catch (Error e) {
            check (e);
        }
        return registry;
    }
}

}
