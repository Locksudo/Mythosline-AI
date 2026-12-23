// The state of a session, built from the engine's messages (table.hpp). The messages are those of
// the engine's DESIGN.md, section 15. Whatever a message lacks, or holds in another form than that
// section gives, is left as the table had it.
#include "core/table.hpp"

#include <QJsonArray>
#include <algorithm>
#include <utility>

namespace app {

using namespace Qt::StringLiterals;

namespace {

// `value` as a whole number, with every digit; none if it is not one.
std::optional<qint64> whole_number(const QJsonValue& value) {
    // toInteger gives back its argument for anything else, so two arguments tell the two apart.
    const qint64 number = value.toInteger(0);
    if (number != value.toInteger(1)) return std::nullopt;
    return number;
}

// The state becomes `state`. A session that is finishing goes on doing so: the turn that was being
// played when the user left still sends its end.
void go(Table& table, State state, Change& change) {
    if (table.state == State::Finishing || table.state == state) return;
    table.state = state;
    change.rest = true;
}

void set_summarising(Table& table, bool summarising, Change& change) {
    if (table.summarising == summarising) return;
    table.summarising = summarising;
    change.rest = true;
}

// The entry of the turn that is being played; null if none is.
Entry* playing(Table& table) {
    if (table.story.isEmpty()) return nullptr;
    Entry& last = table.story.last();
    return last.status == Entry::Status::Playing ? &last : nullptr;
}

void touch_last(const Table& table, Change& change) {
    change.story_from = table.story.size() - 1;
}

// The narration of the reply `reply` in `entry`; the end if none of its text has come.
QList<Item>::iterator streaming(Entry& entry, qint64 reply) {
    return std::find_if(entry.items.begin(), entry.items.end(), [reply](const Item& item) {
        return item.kind == Item::Kind::Narration && item.reply == reply;
    });
}

// ---- What ready and turn_end both hold ----

void read_status(Table& table, const QJsonValue& value, Change& change) {
    if (!value.isArray()) return;
    table.status.clear();
    const QJsonArray lines = value.toArray();
    for (const QJsonValue& line : lines) {
        const QJsonValue label = line["label"_L1];
        const QJsonValue text = line["text"_L1];
        if (label.isString() && text.isString()) {
            table.status.append({label.toString(), text.toString()});
        }
    }
    change.rest = true;
}

void read_budget(Table& table, const QJsonValue& value, Change& change) {
    if (!value.isObject()) return;
    Budget& budget = table.budget;
    budget.used = whole_number(value["used"_L1]).value_or(budget.used);
    const QJsonValue ceiling = value["ceiling"_L1];
    if (ceiling.isNull()) {
        budget.ceiling.reset();
    } else if (const auto number = whole_number(ceiling)) {
        budget.ceiling = number;
    }
    budget.spent = value["spent"_L1].toBool(budget.spent);
    if (const auto number = whole_number(value["total"_L1])) budget.total = number;
    change.rest = true;
}

void read_digest(Table& table, const QJsonValue& value, Change& change) {
    if (!value.isString()) return;
    table.digest = value.toString();
    change.rest = true;
}

// ---- The start ----

// The turn that waits in a game that is continued (BRIEF-S7-10, choice 3), as an entry of the story
// that was put back. After a reopen the story may hold it already.
void add_waiting(Table& table, const QJsonObject& waiting, const QJsonValue& latest,
                 Change& change) {
    if (!table.story.isEmpty() && table.story.last().status == Entry::Status::PutBack) return;
    Entry entry;
    entry.status = Entry::Status::PutBack;
    if (waiting["kind"_L1].toString() == "closing"_L1) {
        entry.kind = Entry::Kind::Closing;
    } else {
        entry.player = waiting["player"_L1].toString();
        entry.line = waiting["text"_L1].toString();
    }
    // A turn that was put back gave its number up, and takes the next one when it is played again.
    if (const auto number = whole_number(latest)) entry.turn = *number + 1;
    table.story.append(std::move(entry));
    touch_last(table, change);
}

void ready(Table& table, const QJsonObject& message, Change& change) {
    table.experience = message["experience"_L1].toString(table.experience);
    if (const QJsonValue players = message["players"_L1]; players.isArray()) {
        table.players.clear();
        const QJsonArray ids = players.toArray();
        for (const QJsonValue& id : ids) {
            if (id.isString()) table.players.append(id.toString());
        }
    }
    table.continued = message["continued"_L1].toBool(table.continued);
    read_status(table, message["status"_L1], change);
    read_budget(table, message["budget"_L1], change);
    read_digest(table, message["digest"_L1], change);
    change.rest = true;

    if (message["opening"_L1].toBool()) {
        go(table, State::Playing, change);
    } else if (const QJsonValue waiting = message["waiting"_L1]; waiting.isObject()) {
        add_waiting(table, waiting.toObject(), message["turn"_L1], change);
        go(table, State::TurnWaits, change);
    } else {
        go(table, State::WaitingForLine, change);
    }
}

// ---- Values ----

void state(Table& table, const QJsonObject& message, Change& change) {
    const QJsonValue entities = message["entities"_L1];
    if (!entities.isObject()) return;
    table.values.clear();
    const QJsonObject by_id = entities.toObject();
    for (auto entity = by_id.begin(); entity != by_id.end(); ++entity) {
        if (entity.value().isObject()) table.values[entity.key()] = entity.value().toObject();
    }
    change.values = true;
}

void change_value(Table& table, const QJsonObject& message, Change& change) {
    const QJsonValue entity = message["entity"_L1];
    const QJsonValue value = message["value"_L1];
    const QJsonValue to = message["to"_L1];
    if (!entity.isString() || !value.isString() || to.isUndefined()) return;
    table.values[entity.toString()][value.toString()] = to;
    change.values = true;
}

// ---- Turns ----

// `opening`, `turn_start` and `closing`: a turn of the kind `kind` begins.
void begin(Table& table, Entry::Kind kind, const QJsonObject& message, Change& change) {
    Entry entry;
    entry.kind = kind;
    entry.turn = whole_number(message["turn"_L1]);
    if (kind == Entry::Kind::Turn) {
        entry.player = message["player"_L1].toString();
        entry.line = message["text"_L1].toString();
    }
    // A closing with no turn of its own: nothing follows it, and the engine ends the session.
    const bool over = kind == Entry::Kind::Closing && message["turn"_L1].isNull();
    if (over) entry.status = Entry::Status::Played;

    // The turn that was put back, played again, takes its own place in the story.
    if (!table.story.isEmpty()) {
        const Entry& last = table.story.last();
        if (last.status == Entry::Status::PutBack && last.kind == entry.kind
            && last.player == entry.player && last.line == entry.line) {
            table.story.removeLast();
        }
    }
    table.story.append(std::move(entry));
    touch_last(table, change);
    go(table, over ? State::Finishing : State::Playing, change);
}

void text(Table& table, const QJsonObject& message, Change& change) {
    Entry* entry = playing(table);
    const qint64 reply = whole_number(message["reply"_L1]).value_or(0);
    const QJsonValue piece = message["text"_L1];
    if (entry == nullptr || reply < 1 || !piece.isString()) return;
    auto item = streaming(*entry, reply);
    if (item == entry->items.end()) {
        Item narration;
        narration.reply = reply;
        entry->items.append(std::move(narration));
        item = entry->items.end() - 1;
    }
    item->text += piece.toString();
    touch_last(table, change);
}

void discard(Table& table, const QJsonObject& message, Change& change) {
    Entry* entry = playing(table);
    const qint64 reply = whole_number(message["reply"_L1]).value_or(0);
    if (entry == nullptr || reply < 1) return;
    const auto item = streaming(*entry, reply);
    if (item == entry->items.end()) return;
    entry->items.erase(item);
    touch_last(table, change);
}

// A roll as `action` holds it; none if a part of it is missing, since half a roll would mislead.
std::optional<Roll> read_roll(const QJsonValue& value) {
    const auto sides = whole_number(value["sides"_L1]);
    const QJsonValue dice = value["dice"_L1];
    if (!sides || !dice.isArray()) return std::nullopt;
    Roll roll;
    roll.sides = *sides;
    roll.tag = value["tag"_L1].toString();
    const QJsonArray faces = dice.toArray();
    for (const QJsonValue& face : faces) {
        const auto number = whole_number(face);
        if (!number) return std::nullopt;
        roll.dice.append(*number);
    }
    return roll;
}

void action(Table& table, const QJsonObject& message, Change& change) {
    Entry* entry = playing(table);
    const QJsonValue name = message["name"_L1];
    if (entry == nullptr || !name.isString()) return;
    Item item;
    item.kind = Item::Kind::Action;
    item.name = name.toString();
    item.args = message["args"_L1].toObject();
    if (message.contains("result"_L1)) item.result = message["result"_L1];
    const QJsonArray rolls = message["rolls"_L1].toArray();
    for (const QJsonValue& value : rolls) {
        if (auto roll = read_roll(value)) item.rolls.append(std::move(*roll));
    }
    entry->items.append(std::move(item));
    touch_last(table, change);
}

void whisper(Table& table, const QJsonObject& message, Change& change) {
    Entry* entry = playing(table);
    const QJsonValue words = message["text"_L1];
    if (entry == nullptr || !words.isString()) return;
    Item item;
    item.kind = Item::Kind::Whisper;
    item.text = words.toString();
    entry->items.append(std::move(item));
    touch_last(table, change);
}

// A notice is for the user whatever its kind, so one that came between two turns would be kept too,
// with the turn before it.
void notice(Table& table, const QJsonObject& message, Change& change) {
    const QJsonValue words = message["text"_L1];
    if (table.story.isEmpty() || !words.isString()) return;
    Item item;
    item.kind = Item::Kind::Notice;
    item.name = message["kind"_L1].toString();
    item.text = words.toString();
    table.story.last().items.append(std::move(item));
    touch_last(table, change);
}

// The whole narration takes the place of the pieces that came.
void set_narration(Entry& entry, const QString& narration) {
    const auto is_narration = [](const Item& item) { return item.kind == Item::Kind::Narration; };
    const auto first = std::find_if(entry.items.begin(), entry.items.end(), is_narration);
    const qsizetype at = first - entry.items.begin();
    entry.items.removeIf(is_narration);
    if (narration.isEmpty()) return;
    Item whole;
    whole.text = narration;
    entry.items.insert(at, std::move(whole));
}

void turn_end(Table& table, const QJsonObject& message, Change& change) {
    read_status(table, message["status"_L1], change);
    read_budget(table, message["budget"_L1], change);
    read_digest(table, message["digest"_L1], change);

    const bool put_back = message["put_back"_L1].toBool();
    bool closed = false;
    if (Entry* entry = playing(table)) {
        entry->status = put_back ? Entry::Status::PutBack : Entry::Status::Played;
        if (const QJsonValue narration = message["narration"_L1]; narration.isString()) {
            set_narration(*entry, narration.toString());
        }
        closed = entry->kind == Entry::Kind::Closing && !put_back;
        touch_last(table, change);
    }
    // After its closing turn the engine ends the session by itself.
    go(table, put_back ? State::TurnWaits : closed ? State::Finishing : State::WaitingForLine,
       change);
}

using Apply = void (*)(Table&, const QJsonObject&, Change&);

// What to do with a message of the type `type`; null for one the app has no use for.
Apply apply_for(const QString& type) {
    if (type == "text"_L1) return text;
    if (type == "change"_L1) return change_value;
    if (type == "action"_L1) return action;
    if (type == "whisper"_L1) return whisper;
    if (type == "notice"_L1) return notice;
    if (type == "discard"_L1) return discard;
    if (type == "turn_end"_L1) return turn_end;
    if (type == "state"_L1) return state;
    if (type == "ready"_L1) return ready;
    if (type == "opening"_L1) {
        return [](Table& table, const QJsonObject& message, Change& change) {
            begin(table, Entry::Kind::Opening, message, change);
        };
    }
    if (type == "turn_start"_L1) {
        return [](Table& table, const QJsonObject& message, Change& change) {
            begin(table, Entry::Kind::Turn, message, change);
        };
    }
    if (type == "closing"_L1) {
        return [](Table& table, const QJsonObject& message, Change& change) {
            begin(table, Entry::Kind::Closing, message, change);
        };
    }
    return nullptr;
}

}  // namespace

Allowed allowed(const Table& table) {
    const bool waits = table.state == State::TurnWaits;
    // Nothing can be played before a session's opening has been.
    const bool opening_waits =
        waits && !table.story.isEmpty() && table.story.last().kind == Entry::Kind::Opening;
    const bool takes_line = (table.state == State::WaitingForLine || waits) && !opening_waits;

    Allowed allowed;
    allowed.say = takes_line && !table.budget.spent;
    allowed.retry = waits;
    allowed.close = takes_line;  // the closing turn may pass the ceiling
    allowed.leave = table.state != State::NotRunning && table.state != State::Finishing
                    && table.state != State::Ended;
    return allowed;
}

Change apply(Table& table, const QJsonObject& message) {
    Change change;
    const QString type = message["type"_L1].toString();
    if (type == "summarising"_L1) {
        set_summarising(table, true, change);
    } else if (const Apply known = apply_for(type)) {
        // The summary is the first thing a turn does, so whatever comes after it says it is over.
        set_summarising(table, false, change);
        known(table, message, change);
    }
    return change;
}

}  // namespace app
