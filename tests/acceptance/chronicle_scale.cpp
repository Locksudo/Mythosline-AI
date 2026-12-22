// acceptance_chronicle_scale (BRIEF-S6-19, choice 1; design section 12): the first part of the
// chronicle-scale test. It writes a copy of the V5 starter grown to 1,000 more entities in its files,
// plays a long scripted chronicle on it in process, and writes the same chronicle as a test case for
// the second part, chronicle_scale_within_budget.cmake, to play with `mythosline test --stats`.
//
//   acceptance_chronicle_scale <starter directory> <work directory>
//
// The work directory is replaced. The program writes into it
//   experience/   the copy of examples/v5_starter, with 800 persons, 100 scenes, 60 facts, 30 promises
//                 and 10 rulings added to its files, every text of realistic length (about 60 to 100
//                 bytes) and every scene naming 2 to 6 people and a fact; and, once the chronicle is
//                 played, experience/scenes/tests/chronicle.toml, the same chronicle as a test case;
//   save/         the save of the chronicle as it is played here.
//
// The chronicle is four sessions of 51 turns each (204 in all), each with its opening and closing,
// played on a fixed seed from a fixed sequence of choices: moves between scenes, entities made, look-
// ups by words and by ID, checks and other actions, and narration of about 2,000 bytes a turn, under
// the starter's context budget of 60,000 tokens (the engine's default). Each role is answered by a
// backend of this program's own, which takes the canned replies the program made and reports each
// call's input tokens as a third, rounded up, of the bytes of the request (its system text, every
// block of its messages and every tool definition, as JSON, each as the Anthropic backend writes it),
// and its output tokens as a third, rounded up, of the reply's bytes (its texts, and each tool call's
// name and arguments). So the engine's estimate follows the requests' real sizes by the engine's own
// rule (design section 14).
//
// It fails unless every turn's context estimate is within 60,000 tokens, with no margin; every request
// to every role is within it by that rule, but for the 1% that a turn's own calls may add (kMargin);
// every session folds at least once; and the chronicle went as planned: every call applied, no notice,
// and the counts above met. It prints the figures: the largest request of each role, every request
// past 60,000, the folds of each session, and the counts.
//
// Exit codes: 0 passed, 1 failed (each reason on standard output), 2 could not run.
//
// A test helper, not part of the engine: it reaches the command-line program's code (cli.hpp, for
// check_experience, roles.hpp for the roles' default settings and platform.hpp for the peak memory)
// through engine_cli, as acceptance_player_lines does, and links nlohmann/json itself.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/dice.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/session.hpp"
#include "platform.hpp"
#include "roles.hpp"

namespace fs = std::filesystem;
using json = nlohmann::json;
using namespace engine;

namespace {

// ---- Fixed figures ----

constexpr std::int64_t kBudget = 60000;            // the context budget the chronicle is played under
// How far past the budget a request may go (Kale's call on BRIEF-S6-19): 1%. The engine measures a
// turn's context once, before its first call, so what the turn's own calls add (a look-up's cards, a
// made entity, an action's result) can take a later call of the turn past the budget (design section
// 14). Every turn's estimate must still be within the budget, with no margin.
constexpr std::int64_t kMargin = kBudget / 100;
constexpr std::int64_t kCeiling = 1000000000;      // the session's ceiling: none to speak of (see below)
constexpr std::uint64_t kSeed = 1987;              // the dice
constexpr std::uint64_t kChoices = 20261219;       // the fixed sequence of choices
constexpr int kSessions = 4;
constexpr int kPlayerTurns = 49;                   // each session's turns between its opening and closing
constexpr std::size_t kPersons = 800;
constexpr std::size_t kScenes = 100;
constexpr std::size_t kFacts = 60;
constexpr std::size_t kPromises = 30;
constexpr std::size_t kRulings = 10;
constexpr std::size_t kNarration = 2000;           // the narrator's replies, about this many bytes

// What the chronicle must hold, at least (the brief's choice 1).
constexpr int kLeastTurns = 200;
constexpr int kLeastMoves = 60;
constexpr int kLeastMade = 40;
constexpr int kLeastLookWords = 40;
constexpr int kLeastLookId = 10;
constexpr std::size_t kLeastEntities = 1000;

const char* const kPlayer = "character.player";
const char* const kChronicle = "chronicle.main";

// ---- A fixed sequence of choices ----

// splitmix64: the same numbers on every platform and compiler, which the standard library's
// distributions do not promise.
class Choices {
public:
    explicit Choices(std::uint64_t seed) : state_(seed) {}
    std::uint64_t next() {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    std::size_t below(std::size_t n) { return static_cast<std::size_t>(next() % n); }
    int between(int low, int high) { return low + static_cast<int>(below(static_cast<std::size_t>(high - low + 1))); }
    template <typename T>
    const T& pick(const std::vector<T>& items) {
        return items[below(items.size())];
    }

private:
    std::uint64_t state_;
};

// ---- Text pools ----

const std::vector<std::string> kFirstNames = {
    "Agnes", "Alasdair", "Ailsa", "Callum", "Catriona", "Dougal", "Eilidh", "Ewan", "Fiona", "Gordon",
    "Grace", "Hamish", "Heather", "Iain", "Innes", "Isobel", "Jamie", "Jean", "Kenneth", "Kirsty",
    "Lachlan", "Lorna", "Malcolm", "Margaret", "Morag", "Murdo", "Neil", "Niamh", "Orla", "Peter",
    "Rhona", "Robert", "Rory", "Ruaridh", "Senga", "Shona", "Stuart", "Tam", "Una", "Wallace",
    "Yusuf", "Zainab", "Priya", "Tomasz", "Agata", "Marco", "Chiara", "Olu", "Femi", "Mei",
    "Hamza", "Leila", "Dmitri", "Sofia", "Arjun", "Nadia", "Euan", "Elspeth", "Archie", "Morven"};

const std::vector<std::string> kSurnames = {
    "Kerr", "Bell", "Murray", "Rennie", "Sinclair", "Drummond", "MacLeod", "Graham", "Lindsay", "Ogilvie",
    "Ramsay", "Hay", "Gillies", "Munro", "Baird", "Crichton", "Dalgleish", "Elliot", "Forbes", "Guthrie",
    "Haig", "Irvine", "Jardine", "Keith", "Laidlaw", "Lumsden", "Moffat", "Napier", "Nairn", "Pringle",
    "Rutherford", "Scott", "Tait", "Urquhart", "Wishart", "Young", "Abernethy", "Balfour", "Cairns", "Darroch",
    "Erskine", "Ferrier", "Gow", "Hendry", "Imrie", "Kinnear", "Leckie", "Mowat", "Niven", "Petrie",
    "Rattray", "Shand", "Telfer", "Waddell", "Yeaman", "Nowak", "Okafor", "Rossi", "Chen", "Brodie"};

struct Place {
    std::string id;    // for scene IDs: lower-case, with underscores
    std::string name;  // as written
};

const std::vector<Place> kPlaces = {
    {"leith", "Leith"},           {"stockbridge", "Stockbridge"},     {"morningside", "Morningside"},
    {"grassmarket", "the Grassmarket"}, {"dean_village", "Dean Village"}, {"canongate", "the Canongate"},
    {"bruntsfield", "Bruntsfield"}, {"portobello", "Portobello"},     {"marchmont", "Marchmont"},
    {"newington", "Newington"},   {"tollcross", "Tollcross"},         {"gorgie", "Gorgie"},
    {"granton", "Granton"},       {"newhaven", "Newhaven"},           {"pleasance", "the Pleasance"},
    {"cowgate", "the Cowgate"},   {"calton", "Calton Hill"},          {"haymarket", "Haymarket"},
    {"fountainbridge", "Fountainbridge"}, {"abbeyhill", "Abbeyhill"}, {"duddingston", "Duddingston"},
    {"liberton", "Liberton"},     {"craigmillar", "Craigmillar"},     {"trinity", "Trinity"},
    {"west_end", "the West End"}};

struct Spot {
    std::string id;     // for scene IDs
    std::string title;  // "The boxing gym"
    std::string what;   // for a description: "a boxing gym"
};

const std::vector<Spot> kSpots = {
    {"docks", "The docks", "the docks"},              {"market", "The night market", "a night market"},
    {"church", "The old church", "an old church"},    {"bar", "The basement bar", "a basement bar"},
    {"close", "The narrow close", "a narrow close"},  {"gym", "The boxing gym", "a boxing gym"},
    {"gallery", "The gallery", "a gallery"},          {"station", "The bus station", "a bus station"},
    {"park", "The park gates", "the gates of a park"}, {"library", "The library", "a library"},
    {"hospital", "The hospital car park", "a hospital car park"}, {"flat", "The top-floor flat", "a top-floor flat"},
    {"warehouse", "The warehouse", "a warehouse"},    {"cemetery", "The cemetery", "a cemetery"},
    {"bridge", "The bridge", "a bridge"},             {"vaults", "The vaults", "the vaults"},
    {"hotel", "The hotel lounge", "a hotel lounge"},  {"chippy", "The chip shop", "a chip shop"},
    {"garage", "The taxi garage", "a taxi garage"},   {"club", "The nightclub", "a nightclub"}};

const std::vector<std::string> kOccupations = {
    "banker", "night nurse", "taxi driver", "archivist", "bouncer", "art dealer", "curate", "anatomy lecturer",
    "bookmaker", "harbour pilot", "chef", "tattooist", "locksmith", "sheriff's clerk", "ghost-walk guide",
    "pathologist", "bus driver", "estate agent", "journalist", "police sergeant", "publican", "organist",
    "fishmonger", "advocate", "removals driver", "security guard", "student", "pharmacist", "gallery owner",
    "cab dispatcher", "club promoter", "conservator", "hotel concierge", "priest", "social worker",
    "debt collector", "boxing coach", "fence", "restorer", "florist"};

// Each with "{place}" for a place's name.
const std::vector<std::string> kClauses = {
    "who keeps the ledgers of the feeding grounds in {place}",
    "who drives the night routes out of {place}",
    "who owes the Prince a favour from the winter of the floods",
    "who runs a shelter for the homeless in {place}",
    "who sells secrets to whoever pays in {place}",
    "who watches the closes of {place} for the Sheriff",
    "who knows every way into the vaults under {place}",
    "who lost a brother to the Second Inquisition",
    "who hides havens for anyone who can pay in {place}",
    "who answers to the Primogen who holds {place}",
    "who keeps a book of debts no one has seen",
    "who was turned in {place} and never left it",
    "who still visits a mortal family in {place}",
    "who carries messages between the Anarchs of {place}",
    "who swears the Masquerade is already broken",
    "who buys blood from a clinic in {place}",
    "who plays cards every night in {place}",
    "who guards the old Elysium in {place}",
    "who paints the same street in {place} each night",
    "who once served the Seneschal and fell from favour",
    "who sings at the late mass in {place}",
    "who has hunted in {place} for forty years",
    "who keeps the keys to the empty houses of {place}",
    "who brokers truces between the gangs of {place}",
    "who collects the rents of {place} for a ghoul family",
    "who reads the obituaries for names they recognise",
    "who has a scar from the riots in {place}",
    "who runs errands for the Nosferatu of {place}",
    "who watches the harbour lights from {place}",
    "who keeps an unregistered surgery in {place}"};

const std::vector<std::string> kClans = {
    "Brujah", "Toreador", "Ventrue", "Nosferatu", "Malkavian", "Tremere", "Gangrel", "Lasombra", "Banu Haqim",
    "Hecata", "Ministry", "Ravnos", "Tzimisce", "Salubri", "Caitiff", "thin-blood", "mortal", "ghoul"};

const std::vector<std::string> kVoices = {
    "low and careful, never finishes a sentence", "bright and quick, laughs too early",
    "flat Leith vowels, says little", "soft, formal, old-fashioned", "loud, warm, calls everyone pal",
    "dry, clipped, never raises it", "hoarse, a smoker's cough", "precise, a lecturer's pauses",
    "sing-song, Highland lilt", "whispers, makes you lean in", "fast, nervous, apologises",
    "slow and patient, a minister's cadence", "cheerful, too cheerful", "cold, every word priced",
    "Glaswegian, blunt, swears fondly", "polite, a little breathless", "gravel, patient, never hurried",
    "warm, amused, careful with names", "mumbles, radio always on", "measured, quotes the old laws"};

const std::vector<std::string> kWants = {
    "A seat on the Prince's council before the year is out", "To be left alone to run the shop as before",
    "To find out who sold the haven to the hunters", "Enough money to leave the city for good",
    "To win back the trust of an old coterie", "To see the Seneschal humiliated in Elysium",
    "A ghoul of their own, loyal and discreet", "To keep the family's name out of the papers",
    "The deed to a building in the Old Town", "To know what really happened at the Leith fire",
    "To be feared rather than pitied", "A night's sleep without the old dream",
    "To pay off a debt before it is called in", "To be the one who finds the missing archivist",
    "Recognition from a sire who never gives it", "Control of the night buses and who rides them"};

const std::vector<std::string> kNeeds = {
    "To admit the old coterie is gone for good", "To forgive the one who turned them",
    "To stop hiding from a past that already knows them", "To ask for help before it is too late",
    "To let a mortal friend go", "To learn that loyalty cannot be bought",
    "To face the Beast instead of feeding it", "To tell the truth once, whatever it costs",
    "To accept being one of the damned", "To stop keeping score",
    "To trust someone outside the family", "To grieve properly for a lost brother",
    "To choose a side and live with it", "To see the city as it is, not as it was"};

const std::vector<std::string> kNoteTemplates = {
    "Owes {other} a favour from the riots; keeps it quiet. Lies about money, never about blood.",
    "Watches {other} for the Sheriff and reports every Sunday. Hates the work and needs the protection.",
    "Fed on {other} once, years ago, and neither has forgotten it. Will not stay in a room with them.",
    "Sells to {other} and to their enemies alike. Drinks only from the willing, and is proud of it.",
    "Was {other}'s mortal friend before the Embrace; still sends a card every Christmas.",
    "Knows where {other} sleeps by day, and has told no one. Yet."};

const std::vector<std::string> kFactTemplates = {
    "{person} signed the deeds to the vaults under {place} over to the Seneschal in 2019.",
    "The Second Inquisition raided a haven in {place} three winters ago; {person} was never found.",
    "{person} keeps the only copy of the old Elysium ledger in a safe in {place}.",
    "The Prince has not been seen outside Holyrood since {person} vanished from {place}.",
    "{person} was Embraced in {place} on the night of the 1971 fire, against the Prince's law.",
    "The Anarchs of {place} pay {person} a tithe of blood every new moon.",
    "A hunter cell has watched the closes of {place} since {person} spoke to the police.",
    "{person} owes the Tremere chantry a debt that comes due at the spring equinox."};

const std::vector<std::string> kPromiseTemplates = {
    "I will keep your name out of the Seneschal's ledger until the spring.",
    "I will come when you call, once, and ask nothing about why.",
    "No blood will be taken in {place} while your sister lives there.",
    "I will tell no one what I saw in the vaults under {place}.",
    "Your debt is paid the night you bring me the archivist alive.",
    "I will stand with you at Elysium when the Primogen calls for a vote.",
    "You may hunt in {place} until the end of the year, and not a night longer.",
    "I will return the letter unopened, and you will forget my face."};

const std::vector<std::string> kRulingTemplates = {
    "Edict of the Prince: no feeding within sight of the castle esplanade after midnight.",
    "By the Sheriff's word, any Kindred found in {place} after the curfew answers for it at Elysium.",
    "Elysium is held in {place} on the first night of each month; violence there is a breach of the peace.",
    "The Prince has closed {place} to hunting until the hunters' cell is found.",
    "A debt sworn before witnesses binds as an oath, and breaking it is a matter for the Harpies.",
    "No Kindred may make a ghoul of a police officer without the Seneschal's leave."};

const std::vector<std::string> kClockTitles = {
    "The hunters close in on the haven", "The Seneschal's patience with the coterie",
    "The fire spreads through the vaults", "The Prince's council votes on the edict",
    "The Harpies' story about the coterie spreads", "The ghoul family loses its nerve"};

const std::vector<std::string> kRumourTemplates = {
    "They say {person} has been feeding on tourists in {place} and the Sheriff looks away.",
    "Word in {place} is that the Prince has not fed in a month and is no longer quite himself.",
    "Someone has been asking after the old Elysium ledger in {place}, with money to spend.",
    "The hunters in {place} have a priest with them, and he knows the old words.",
    "{person} is said to have diablerised a sire, and the Tremere are asking questions."};

// The narrator's sentences: {scene}, {person}, {other} and {place} are filled in.
const std::vector<std::string> kNarrationSentences = {
    "Rain comes sideways off the Forth and finds every gap in your coat.",
    "{person} looks up when you come in, and for a moment says nothing at all.",
    "The lights of {place} smear across the wet stones, orange and tired.",
    "Somewhere above you a window opens, a radio plays half a song, and the window shuts again.",
    "{person} speaks quietly, as if the walls had been listening for years.",
    "\"You took your time,\" {person} says. \"I was starting to think you'd thought better of it.\"",
    "The air in {scene} smells of diesel, old beer and something sweeter underneath.",
    "Your Beast stirs at the sound of a heartbeat close by, quick and frightened.",
    "{other} watches from across the room, and does not pretend otherwise.",
    "A bus goes past outside, empty but for the driver, who does not look at you.",
    "The silence after the question goes on a little too long.",
    "{person} turns a ring on one finger, round and round, while deciding how much to say.",
    "Footsteps cross the floor above and stop directly over your head.",
    "\"Not here,\" {other} says, and glances at the door. \"Not tonight.\"",
    "The cold has a way of getting into the bones of the city after midnight, even yours.",
    "Someone has scratched a mark into the doorframe of {scene}: a crown with a line through it.",
    "{person} laughs, short and without humour, and pours a drink nobody touches.",
    "Down the street a dog starts barking, and then, all at once, it stops.",
    "You catch the smell of blood on {other}'s cuff, fresh, and not their own.",
    "\"Ask me again tomorrow,\" {person} says, \"and you might get a different answer.\"",
    "The clock on the wall of {scene} is twelve minutes slow and nobody has ever fixed it.",
    "A phone buzzes in a coat pocket; {other} lets it ring out.",
    "The street lamps of {place} flicker, steady, and flicker again.",
    "{person} leans closer. Their voice drops below the hum of the fridge.",
    "There are fewer people about than there should be on a night like this.",
    "Whatever {other} came here to say, it is not being said yet."};

const std::vector<std::string> kLooksAround = {
    "I look around {scene} and take in who is here tonight.",
    "I keep my back to the wall and listen to what people are saying.",
    "I ask {person} what has changed in {place} since I was last here.",
    "I watch {person} carefully, trying to read what they are not saying.",
    "I sit down across from {person} and wait for them to speak first.",
    "I tell {person} I need a favour, and that I can pay for it.",
    "I ask {person} whether the hunters have been seen in {place} again.",
    "I let {person} talk, and keep an eye on {other} by the door."};

// ---- Generated content ----

struct Person {
    std::string id;       // person.agnes_kerr
    std::string first;
    std::string surname;
    std::string pronoun;
    std::string occupation;
    std::string place;    // a place's name
};

struct SceneInfo {
    std::string id;
    std::string title;
    std::string place;                // a place's name
    std::vector<std::string> people;  // the persons it names
};

struct World {
    std::vector<Person> persons;
    std::map<std::string, std::size_t> person_by_id;
    std::vector<SceneInfo> scenes;
    std::vector<std::string> facts;
    std::vector<std::string> promises;
    std::vector<std::string> rulings;
    std::set<std::string> ids;  // every entity ID written or made
};

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
    return text;
}

std::string lower_id(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c >= 'A' && c <= 'Z') {
            out += static_cast<char>(c - 'A' + 'a');
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out += c;
        } else if (!out.empty() && out.back() != '_') {
            out += '_';
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

std::string full_name(const Person& p) {
    return p.first + " " + p.surname;
}

// A TOML basic string: the text in double quotes, with backslashes, quotes and control characters
// escaped. Everything else, UTF-8 included, is written as it is.
std::string toml_string(const std::string& text) {
    std::string out = "\"";
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (ch == '"') {
            out += "\\\"";
        } else if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\t') {
            out += "\\t";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (c < 0x20 || c == 0x7F) {
            static const char* const digits = "0123456789ABCDEF";
            out += "\\u00";
            out += digits[c >> 4];
            out += digits[c & 0xF];
        } else {
            out += ch;
        }
    }
    return out + "\"";
}

// A key as TOML writes it: bare when it can be, quoted otherwise ("attribute.charisma").
std::string toml_key(const std::string& key) {
    bool bare = !key.empty();
    for (const char c : key) {
        bare = bare && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '-');
    }
    return bare ? key : toml_string(key);
}

// A JSON value as a TOML inline value, on one line.
std::string toml_value(const json& j) {
    if (j.is_string()) return toml_string(j.get<std::string>());
    if (j.is_boolean()) return j.get<bool>() ? "true" : "false";
    if (j.is_number_integer()) return std::to_string(j.get<std::int64_t>());
    if (j.is_array()) {
        std::string out = "[";
        for (std::size_t i = 0; i < j.size(); ++i) out += (i > 0 ? ", " : "") + toml_value(j[i]);
        return out + "]";
    }
    if (j.is_object()) {
        std::string out = "{ ";
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out += (first ? "" : ", ") + toml_key(it.key()) + " = " + toml_value(it.value());
            first = false;
        }
        return out + (first ? "}" : " }");
    }
    throw std::runtime_error("no TOML form for " + j.dump());
}

void write_file(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    if (!file) throw std::runtime_error("cannot write '" + path.generic_string() + "'");
}

// "a" or "an" before `word`.
std::string article(const std::string& word) {
    const char c = word.empty() ? 'x' : word.front();
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') ? "an " : "a ";
}

// The persons: 800 different names, each with an epithet of 60 to 110 bytes.
void make_persons(World& world, Choices& choose) {
    std::set<std::string> taken = {"person.tobias_reid", "person.ines_moreau", "person.night_porter"};
    while (world.persons.size() < kPersons) {
        Person p;
        p.first = choose.pick(kFirstNames);
        p.surname = choose.pick(kSurnames);
        p.id = "person." + lower_id(p.first + "_" + p.surname);
        if (taken.count(p.id) != 0) continue;
        taken.insert(p.id);
        const std::size_t roll = choose.below(10);
        p.pronoun = roll < 4 ? "she" : roll < 8 ? "he" : "they";
        p.occupation = choose.pick(kOccupations);
        p.place = choose.pick(kPlaces).name;
        world.person_by_id[p.id] = world.persons.size();
        world.persons.push_back(std::move(p));
        world.ids.insert(world.persons.back().id);
    }
}

std::string epithet_of(const Person& p, Choices& choose) {
    for (;;) {
        std::string clause = replace_all(choose.pick(kClauses), "{place}", p.place);
        std::string e = full_name(p) + ", " + article(p.occupation) + p.occupation + " " + clause;
        if (e.size() >= 60 && e.size() <= 110) return e;
    }
}

std::string person_file(const World& world, const Person& p, Choices& choose) {
    const Person& other = world.persons[choose.below(world.persons.size())];
    std::string out = "name = " + toml_string(full_name(p)) + "\n";
    out += "epithet = " + toml_string(epithet_of(p, choose)) + "\n";
    out += "pronoun = " + toml_string(p.pronoun) + "\n";
    out += "voice = " + toml_string(choose.pick(kVoices)) + "\n";
    out += "clan = " + toml_string(choose.pick(kClans)) + "\n";
    out += "want = " + toml_string(choose.pick(kWants)) + "\n";
    out += "need = " + toml_string(choose.pick(kNeeds)) + "\n";
    out += "notes = " + toml_string(replace_all(choose.pick(kNoteTemplates), "{other}", full_name(other))) + "\n";
    out += "alias = [" + toml_string(p.surname) + ", " + toml_string("the " + p.occupation) + "]\n";
    return out;
}

// Up to `n` persons, chosen with those of `place` first, none twice.
std::vector<std::string> people_at(const World& world, const std::string& place, std::size_t n, Choices& choose) {
    std::vector<std::string> local;
    for (const Person& p : world.persons) {
        if (p.place == place) local.push_back(p.id);
    }
    std::vector<std::string> out;
    while (out.size() < n) {
        const std::string& id = !local.empty() && choose.below(4) != 0
                                    ? local[choose.below(local.size())]
                                    : world.persons[choose.below(world.persons.size())].id;
        if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    }
    return out;
}

std::string list_of(const std::vector<std::string>& items) {
    std::string out = "[";
    for (std::size_t i = 0; i < items.size(); ++i) out += (i > 0 ? ", " : "") + toml_string(items[i]);
    return out + "]";
}

const Person& person(const World& world, const std::string& id) {
    return world.persons.at(world.person_by_id.at(id));
}

// Writes the 1,000 entity files into `root`, a copy of the starter.
void write_world(const fs::path& root, World& world, Choices& choose) {
    make_persons(world, choose);
    for (const Person& p : world.persons) {
        write_file(root / "setting" / "persons" / (p.id.substr(7) + ".toml"), person_file(world, p, choose));
    }

    // Facts first, since each scene cites one.
    std::set<std::string> fact_ids;
    while (world.facts.size() < kFacts) {
        const Person& p = world.persons[choose.below(world.persons.size())];
        const Place& place = choose.pick(kPlaces);
        std::string text = replace_all(replace_all(choose.pick(kFactTemplates), "{person}", full_name(p)), "{place}",
                                       place.name);
        if (text.size() < 60 || text.size() > 120) continue;
        std::string id = "fact." + place.id + "_" + lower_id(p.surname);
        if (fact_ids.count(id) != 0) continue;
        fact_ids.insert(id);
        world.facts.push_back(id);
        world.ids.insert(id);
        write_file(root / "setting" / "facts" / (id.substr(5) + ".toml"), "text = " + toml_string(text) + "\n");
    }

    std::set<std::string> scene_ids;
    while (world.scenes.size() < kScenes) {
        const Place& place = choose.pick(kPlaces);
        const Spot& spot = choose.pick(kSpots);
        SceneInfo s;
        s.id = "scene." + place.id + "_" + spot.id;
        if (scene_ids.count(s.id) != 0) continue;
        scene_ids.insert(s.id);
        s.title = spot.title + " in " + place.name;
        s.place = place.name;
        s.people = people_at(world, place.name, static_cast<std::size_t>(choose.between(2, 6)), choose);
        const std::string& fact = choose.pick(world.facts);
        std::string description = "At night " + spot.what + " in " + place.name +
                                  " keeps its own hours and its own company. " +
                                  replace_all(choose.pick(kNarrationSentences), "{scene}", spot.what);
        description = replace_all(replace_all(replace_all(description, "{person}", full_name(person(world, s.people[0]))),
                                              "{other}", full_name(person(world, s.people[1]))),
                                  "{place}", place.name);
        std::vector<std::string> characters = {kPlayer};
        characters.insert(characters.end(), s.people.begin(), s.people.end());
        std::string out = "title = " + toml_string(s.title) + "\n";
        out += "description = " + toml_string(description) + "\n";
        out += "characters = " + list_of(characters) + "\n";
        out += "cites = " + list_of({fact}) + "\n";
        out += "chronicle = \"chronicle.main\"\n";
        write_file(root / "scenes" / (s.id.substr(6) + ".toml"), out);
        world.ids.insert(s.id);
        world.scenes.push_back(std::move(s));
    }

    while (world.promises.size() < kPromises) {
        const Person& by = world.persons[choose.below(world.persons.size())];
        const Person& to = world.persons[choose.below(world.persons.size())];
        if (by.id == to.id) continue;
        const std::string id = "promise." + lower_id(by.surname + "_to_" + to.surname);
        if (world.ids.count(id) != 0) continue;
        const Person& witness = world.persons[choose.below(world.persons.size())];
        // One choice to a statement: the order of a call's arguments differs between compilers.
        const std::string& words = choose.pick(kPromiseTemplates);
        const std::string& where = choose.pick(kPlaces).name;
        std::string out = "words = " + toml_string(replace_all(words, "{place}", where)) + "\n";
        out += "made_by = " + toml_string(by.id) + "\n";
        out += "owed_to = " + toml_string(to.id) + "\n";
        out += "witnesses = " + list_of({witness.id}) + "\n";
        write_file(root / "setting" / "promises" / (id.substr(8) + ".toml"), out);
        world.ids.insert(id);
        world.promises.push_back(id);
    }

    static const std::vector<std::string> kActions = {"action.feed", "action.check", "action.rouse",
                                                      "action.damage"};
    for (std::size_t i = 0; world.rulings.size() < kRulings; ++i) {
        const Place& place = kPlaces[i % kPlaces.size()];
        const std::string text = replace_all(kRulingTemplates[i % kRulingTemplates.size()], "{place}", place.name);
        const std::string id = "ruling.edict_" + place.id;
        std::string out = "words = " + toml_string(text) + "\n";
        out += "level = \"chronicle\"\n";
        out += "applies_to = " + list_of({kActions[i % kActions.size()]}) + "\n";
        write_file(root / "rules" / "rulings" / (id.substr(7) + ".toml"), out);
        world.ids.insert(id);
        world.rulings.push_back(id);
    }
}

// ---- The plan ----

struct Reply {
    std::string text;  // the thinker's own words; may be empty
    std::string call;  // the tool it calls
    json args = json::object();
};

enum class Kind { Opening, Player, Closing };

struct PlannedTurn {
    Kind kind = Kind::Player;
    int session = 0;          // from 1
    int number = 0;           // the test case's numbering of its [[turn]]s, from 1; 0 for [opening]
    std::string line;         // the player's line
    std::vector<Reply> thinker;
    std::string narration;
    std::string event;        // one sentence of what happened, for the summaries
};

// The counts the brief asks for, kept as the plan is made.
struct Counts {
    int moves = 0;
    int made = 0;
    int look_words = 0;
    int look_id = 0;
};

class Planner {
public:
    Planner(World& world, Choices& choose) : world_(world), choose_(choose) {}

    std::vector<PlannedTurn> plan() {
        std::vector<PlannedTurn> turns;
        int number = 0;
        for (int s = 1; s <= kSessions; ++s) {
            made_this_session_.clear();
            turns.push_back(opening(s, s == 1 ? 0 : ++number));
            for (int t = 1; t <= kPlayerTurns; ++t) turns.push_back(player_turn(s, t, ++number));
            turns.push_back(closing(s, ++number));
        }
        return turns;
    }

    const Counts& counts() const { return counts_; }

private:
    // ---- What is where ----

    const SceneInfo& scene() const { return scenes_.at(scene_); }

    std::string someone_here() {
        const std::vector<std::string>& here = scene().people;
        return here.empty() ? world_.persons[choose_.below(world_.persons.size())].id : here[choose_.below(here.size())];
    }

    std::string name_of(const std::string& id) {
        const auto found = made_names_.find(id);
        if (found != made_names_.end()) return found->second;
        return full_name(person(world_, id));
    }

    std::string fill(const std::string& text) {
        const std::string a = someone_here();
        std::string b = someone_here();
        const std::vector<std::string>& here = scene().people;
        if (b == a && here.size() > 1) {
            const auto at = static_cast<std::size_t>(std::find(here.begin(), here.end(), a) - here.begin());
            b = here[(at + 1) % here.size()];
        }
        std::string out = replace_all(text, "{person}", name_of(a));
        out = replace_all(out, "{other}", name_of(b));
        out = replace_all(out, "{scene}", scene().title);
        return replace_all(out, "{place}", scene().place);
    }

    // About kNarration bytes of narration, in short paragraphs, ending on the question.
    std::string narration() {
        std::string out;
        std::string paragraph;
        int in_paragraph = 0;
        while (out.size() + paragraph.size() < kNarration - 120) {
            if (!paragraph.empty()) paragraph += ' ';
            paragraph += fill(choose_.pick(kNarrationSentences));
            if (++in_paragraph == 3) {
                out += paragraph + "\n\n";
                paragraph.clear();
                in_paragraph = 0;
            }
        }
        if (!paragraph.empty()) out += paragraph + "\n\n";
        return out + "What do you do?";
    }

    Reply narrate(const std::string& beat, const std::string& said = std::string()) {
        Reply r;
        r.call = "engine.narrate";
        r.args["beat"] = beat + " In " + scene().title + ", " + scene().place + ", night " +
                         std::to_string(session_night_) + ".";
        if (!said.empty()) r.args["spoken"] = json::array({said});
        r.args["subtext"] = "Nobody here says all they know; let it show in what they do, not in what you say of them.";
        r.args["never"] = json::array({"Never say what the character thinks or decides."});
        return r;
    }

    Reply call(const std::string& name, json args, std::string text = std::string()) {
        Reply r;
        r.text = std::move(text);
        r.call = name;
        r.args = std::move(args);
        return r;
    }

    // ---- Turns ----

    PlannedTurn opening(int s, int number) {
        session_night_ = s;
        PlannedTurn t;
        t.kind = Kind::Opening;
        t.session = s;
        t.number = number;
        if (s == 1) {
            scene_ = "scene.session_zero";
            scenes_[scene_] = SceneInfo{scene_, "Session zero", "Edinburgh", {}};
            t.thinker.push_back(narrate("Session zero opens: ask who the character was in life, and what they are now."));
            t.event = "The chronicle opened in Edinburgh, with Isla Duncan not yet made.";
        } else {
            t.thinker.push_back(call("engine.narrate",
                                     json{{"beat", "Dusk on night " + std::to_string(s) + ". Last time: " + last_event_ +
                                                       " Open in " + scene().title + "."}},
                                     "The record's card says where we stopped. Recap, then open on the scene."));
            t.event = "Night " + std::to_string(s) + " began at dusk in " + scene().title + ".";
        }
        t.narration = narration();
        return t;
    }

    PlannedTurn closing(int s, int number) {
        PlannedTurn t;
        t.kind = Kind::Closing;
        t.session = s;
        t.number = number;
        // Mark to fade up to two of the session's made persons, rumours or promises.
        int faded = 0;
        for (const std::string& id : made_this_session_) {
            if (faded == 2) break;
            if (id.rfind("person.", 0) == 0 || id.rfind("rumour.", 0) == 0 || id.rfind("promise.", 0) == 0) {
                t.thinker.push_back(call("engine.set_value", json{{"entity", id}, {"value", "faded"}, {"to", "true"}},
                                         faded == 0 ? "Not worth carrying forward: fade them." : ""));
                ++faded;
            }
        }
        const std::string record = "session_record.night_" + std::to_string(s);
        std::string summary = "Night " + std::to_string(s) + ". " + last_event_ + " Isla moved between " +
                              std::to_string(moves_this_session_) + " places tonight, and made " +
                              std::to_string(made_this_session_.size()) +
                              " new acquaintances, debts and rumours. Threads left open: who sold the haven, and "
                              "what the Seneschal wants with the old ledger.";
        t.thinker.push_back(call("engine.create",
                                 json{{"kind", "session_record"},
                                      {"name", "night_" + std::to_string(s)},
                                      {"values",
                                       {{"title", "Night " + std::to_string(s) + ": Isla Duncan in " + scene().place},
                                        {"summary", summary}}}}));
        counts_.made += 1;
        world_.ids.insert(record);
        t.thinker.push_back(narrate("Dawn comes. Isla makes for shelter before the light."));
        t.narration = narration();
        t.event = "At dawn the night ended.";
        moves_this_session_ = 0;
        return t;
    }

    // A move to another scene: one of the files' scenes, or one made in play.
    Reply move(PlannedTurn& t) {
        std::string to;
        do {
            to = choose_.below(5) == 0 && !made_scenes_.empty() ? choose_.pick(made_scenes_)
                                                                 : choose_.pick(world_.scenes).id;
        } while (to == scene_);
        const auto known = std::find_if(world_.scenes.begin(), world_.scenes.end(),
                                        [&](const SceneInfo& s) { return s.id == to; });
        if (known != world_.scenes.end()) scenes_[to] = *known;
        scene_ = to;
        ++counts_.moves;
        ++moves_this_session_;
        t.event = "Isla went to " + scene().title + ".";
        return call("action.move", json{{"scene", to}}, "She wants to go; move the story there.");
    }

    // A made entity of a kind chosen in turn.
    Reply make(PlannedTurn& t) {
        static const std::vector<std::string> kinds = {"person", "promise", "clock", "rumour", "fact",
                                                       "scene",  "person",  "secret_clock", "ruling", "person"};
        const std::string& kind = kinds[made_turns_++ % kinds.size()];
        json values;
        std::string name;
        const std::string here = someone_here();
        if (kind == "person") {
            Person p;
            do {
                p.first = choose_.pick(kFirstNames);
                p.surname = choose_.pick(kSurnames);
                name = lower_id(p.first + "_" + p.surname) + "_" + std::to_string(made_turns_);
            } while (world_.ids.count("person." + name) != 0);
            p.occupation = choose_.pick(kOccupations);
            p.place = scene().place;
            const std::string full = full_name(p);
            values = {{"name", full},
                      {"epithet", full + ", " + article(p.occupation) + p.occupation + " met in " + scene().title},
                      {"pronoun", choose_.below(2) == 0 ? "she" : "he"},
                      {"voice", choose_.pick(kVoices)},
                      {"clan", choose_.pick(kClans)},
                      {"want", choose_.pick(kWants)},
                      {"alias", json::array({p.surname})}};
            made_names_["person." + name] = full;
            t.event = "Isla met " + full + " in " + scene().title + ".";
        } else if (kind == "promise") {
            name = "isla_to_" + lower_id(name_of(here)) + "_" + std::to_string(made_turns_);
            values = {{"words", "I will find out who sold your haven, and I will tell you first."},
                      {"made_by", kPlayer},
                      {"owed_to", here}};
            t.event = "Isla promised " + name_of(here) + " to find out who sold the haven.";
        } else if (kind == "clock" || kind == "secret_clock") {
            name = lower_id(scene().place) + "_" + std::to_string(made_turns_);
            values = {{"title", choose_.pick(kClockTitles)}, {"segments", 6}};
            t.event = "Something began to close in on Isla in " + scene().place + ".";
        } else if (kind == "rumour") {
            name = "word_in_" + lower_id(scene().place) + "_" + std::to_string(made_turns_);
            values = {{"words", fill(choose_.pick(kRumourTemplates))}, {"true", choose_.below(2) == 0}};
            t.event = "Isla heard a rumour in " + scene().place + ".";
        } else if (kind == "fact") {
            name = "told_" + lower_id(scene().place) + "_" + std::to_string(made_turns_);
            values = {{"text", fill(choose_.pick(kFactTemplates))}};
            made_facts_.push_back("fact." + name);
            t.event = "Isla learned something true about " + scene().place + ".";
        } else if (kind == "scene") {
            name = lower_id(scene().place) + "_haven_" + std::to_string(made_turns_);
            values = {{"title", "A safe house in " + scene().place},
                      {"description", "A flat with blacked-out windows and a back stair, lent to Isla for the night."},
                      {"characters", json::array({kPlayer, here})}};
            const std::string id = "scene." + name;
            made_scenes_.push_back(id);
            scenes_[id] = SceneInfo{id, "A safe house in " + scene().place, scene().place, {here}};
            t.event = "Isla was lent a safe house in " + scene().place + ".";
        } else {  // ruling
            name = "edict_" + std::to_string(made_turns_);
            values = {{"words", "By the Prince's word, the vaults under " + scene().place + " are closed to all Kindred."},
                      {"level", "chronicle"},
                      {"applies_to", json::array({"action.feed"})}};
            t.event = "The Prince closed the vaults under " + scene().place + ".";
        }
        const std::string id = kind + "." + name;
        world_.ids.insert(id);
        made_this_session_.push_back(id);
        ++counts_.made;
        return call("engine.create", json{{"kind", kind}, {"name", name}, {"values", values}},
                    "Give them a card at once, before narrating.");
    }

    Reply look_words(PlannedTurn& t) {
        ++counts_.look_words;
        json words = json::array();
        const std::size_t how = choose_.below(4);
        if (how == 0) {
            const Person& p = world_.persons[choose_.below(world_.persons.size())];
            words.push_back(p.occupation);
            words.push_back(p.place);
            t.event = "Isla asked after the " + p.occupation + " from " + p.place + ".";
        } else if (how == 1 && !made_names_.empty()) {
            auto it = made_names_.begin();
            std::advance(it, static_cast<std::ptrdiff_t>(choose_.below(made_names_.size())));
            words.push_back(it->second);
            t.event = "Isla asked after " + it->second + ".";
        } else {
            const Person& p = world_.persons[choose_.below(world_.persons.size())];
            words.push_back(p.first);
            words.push_back(p.surname);
            t.event = "Isla asked after " + full_name(p) + ".";
        }
        return call("engine.look", json{{"words", words}}, "Who is that? Look them up before answering.");
    }

    Reply look_id(PlannedTurn& t) {
        ++counts_.look_id;
        std::string id;
        const std::size_t how = choose_.below(3);
        if (how == 0) {
            id = choose_.pick(world_.facts);
        } else if (how == 1) {
            id = choose_.pick(world_.promises);
        } else {
            id = world_.persons[choose_.below(world_.persons.size())].id;
        }
        t.event = "Isla remembered something about " + id + ".";
        return call("engine.look", json{{"id", id}});
    }

    Reply action(PlannedTurn& t) {
        static const std::vector<std::string> kinds = {"check", "sense", "rouse", "check", "spot",
                                                       "feed",  "check", "damage", "learn", "time"};
        const std::string& kind = kinds[action_turns_++ % kinds.size()];
        if (kind == "check") {
            static const std::vector<std::vector<std::string>> pools = {
                {"attribute.charisma", "skill.persuasion"},
                {"attribute.wits", "skill.awareness"},
                {"attribute.resolve", "skill.intimidation"}};
            t.event = "Isla tried her luck with " + name_of(someone_here()) + ".";
            return call("action.check",
                        json{{"character", kPlayer}, {"pool", choose_.pick(pools)}, {"difficulty", choose_.between(1, 4)}},
                        "Uncertain: roll before narrating.");
        }
        if (kind == "sense" || kind == "spot") {
            t.event = "Isla watched the room closely.";
            return call("action." + kind,
                        json{{"character", kPlayer},
                             {"pool", json::array({"attribute.wits", "skill.awareness"})},
                             {"difficulty", choose_.between(2, 3)}});
        }
        if (kind == "rouse") {
            t.event = "Isla woke the blood.";
            return call("action.rouse", json{{"character", kPlayer}});
        }
        if (kind == "feed") {
            t.event = "Isla fed.";
            return call("action.feed", json{{"character", kPlayer}, {"amount", choose_.between(1, 3)}});
        }
        if (kind == "damage") {
            t.event = "Isla was hurt in a scuffle.";
            return call("action.damage",
                        json{{"character", kPlayer}, {"tracker", "health"}, {"kind", "superficial"}, {"amount", 1}});
        }
        if (kind == "learn") {
            const std::string fact = !made_facts_.empty() && choose_.below(2) == 0 ? choose_.pick(made_facts_)
                                                                                    : choose_.pick(world_.facts);
            t.event = "Isla learned " + fact + ".";
            return call("action.learn", json{{"character", kPlayer}, {"fact", fact}});
        }
        t.event = "Time passed.";
        return call("action.pass_time", json{{"minutes", choose_.between(10, 30)}});
    }

    PlannedTurn player_turn(int s, int k, int number) {
        PlannedTurn t;
        t.kind = Kind::Player;
        t.session = s;
        t.number = number;
        if (s == 1 && k == 1) {
            t.line = "I'm Isla Duncan, she/her: a night-shift pharmacist, turned by a Tremere three winters ago. "
                     "Intelligence 4; Wits, Stamina and Composure 3; Charisma 1. A specialist, in science.";
            t.thinker.push_back(call("action.create_character",
                                     json{{"name", "Isla Duncan"},
                                          {"concept", "A night-shift pharmacist, turned three winters ago"},
                                          {"clan", "Tremere"},
                                          {"pronoun", "she"},
                                          {"voice", "quiet, exact, a chemist's patience"},
                                          {"attribute_4", "attribute.intelligence"},
                                          {"attributes_3", json::array({"attribute.wits", "attribute.stamina", "attribute.composure"})},
                                          {"attribute_1", "attribute.charisma"},
                                          {"skills_4", json::array({"skill.science"})},
                                          {"skills_3", json::array({"skill.medicine", "skill.academics", "skill.investigation"})},
                                          {"skills_2", json::array({"skill.awareness", "skill.insight", "skill.stealth"})},
                                          {"skills_1", json::array({"skill.persuasion", "skill.drive", "skill.etiquette"})}},
                                     "The ratings fit the spread. Make her."));
            t.thinker.push_back(call("engine.set_value", json{{"entity", kChronicle}, {"value", "date"}, {"to", "Friday 3 March 2028"}}));
            t.thinker.push_back(call("engine.set_value",
                                     json{{"entity", kPlayer}, {"value", "want"}, {"to", "To keep the pharmacy and her mother's flat as if nothing had changed"}}));
            t.thinker.push_back(call("engine.set_value",
                                     json{{"entity", kPlayer}, {"value", "need"}, {"to", "To accept what she is before it costs someone their life"}}));
            t.thinker.push_back(move(t));
            t.thinker.push_back(narrate("Isla Duncan is made. Take her into the city."));
            t.event = "Isla Duncan, a pharmacist turned by a Tremere, was made, and went out into the city.";
            t.narration = narration();
            return t;
        }

        // A cycle of seven turns: move; look up by words; talk; make; move; act; look up by ID or
        // words. Every third cycle the talk is a move too, and in odd cycles the act makes something.
        const int cycle = (k - 1) / 7;
        const int slot = (k - 1) % 7;
        const std::string here = someone_here();
        t.line = fill(choose_.pick(kLooksAround));
        std::string said;
        switch (slot) {
            case 0:
            case 4:
                t.thinker.push_back(move(t));
                if (choose_.below(3) == 0) {
                    t.thinker.push_back(call("action.pass_time", json{{"minutes", choose_.between(10, 40)}}));
                }
                t.line = "I leave and head for " + scene().title + ", and take the long way round.";
                break;
            case 1:
                t.thinker.push_back(look_words(t));
                if (choose_.below(3) == 0) t.thinker.push_back(action(t));
                break;
            case 2:
                if (cycle % 3 == 1) {
                    t.thinker.push_back(move(t));
                    t.line = "I've heard enough. I go to " + scene().title + ".";
                } else {
                    said = name_of(here) + " says: \"Not everyone in " + scene().place + " is who they say they are.\"";
                    t.event = "Isla talked with " + name_of(here) + ".";
                }
                break;
            case 3:
                t.thinker.push_back(make(t));
                break;
            case 5:
                t.thinker.push_back(cycle % 2 == 0 ? make(t) : action(t));
                break;
            default:
                t.thinker.push_back(cycle % 2 == 0 ? look_id(t) : look_words(t));
                if (cycle % 2 == 0 && choose_.below(2) == 0) t.thinker.push_back(look_words(t));
                break;
        }
        t.thinker.push_back(narrate(t.event, said));
        t.narration = narration();
        last_event_ = t.event;
        return t;
    }

    World& world_;
    Choices& choose_;
    Counts counts_;
    std::string scene_;
    std::map<std::string, SceneInfo> scenes_;
    std::map<std::string, std::string> made_names_;  // made persons' IDs and names
    std::vector<std::string> made_scenes_;
    std::vector<std::string> made_facts_;
    std::vector<std::string> made_this_session_;
    std::string last_event_ = "Isla went out into the city.";
    int made_turns_ = 0;
    int action_turns_ = 0;
    int moves_this_session_ = 0;
    int session_night_ = 1;
};

// ---- The backends ----

// The bytes of a reply: its texts, and each tool call's name and arguments.
std::size_t reply_bytes(const Response& r) {
    std::size_t n = 0;
    for (const Block& b : r.content) {
        if (const auto* text = std::get_if<TextBlock>(&b)) n += text->text.size();
        if (const auto* call = std::get_if<ToolCall>(&b)) n += call->name.size() + call->args_json.size();
    }
    return n;
}

// The bytes of a request by the brief's rule: its system text, every block of its messages and every
// tool definition, as JSON. Each is written as the Anthropic backend writes it (anthropic_request_json,
// which needs no network), cache markers included, and the body's other members, the model, the
// reply limit and the effort, are left out.
std::size_t request_bytes(const Request& req, const AnthropicConfig& config) {
    const json body = json::parse(anthropic_request_json(req, config));
    json counted = json::object();
    for (const char* member : {"system", "messages", "tools"}) {
        if (body.contains(member)) counted[member] = body[member];
    }
    return counted.dump(-1, ' ', false, json::error_handler_t::replace).size();
}

int third(std::size_t bytes) {
    return static_cast<int>(bytes / 3 + (bytes % 3 != 0 ? 1 : 0));
}

struct Largest {
    int tokens = 0;
    int turn = 0;  // the test case's turn number of the call
};

// One role's backend: hands out the replies queued for it, and measures every request.
class Measured : public ModelBackend {
public:
    Measured(std::string role, AnthropicConfig config, std::vector<std::string>& failures)
        : role_(std::move(role)), config_(std::move(config)), failures_(failures) {}

    std::function<Response()> make;  // when set and nothing is queued: makes the reply (the summary's)
    std::deque<Response> queue;
    std::vector<Response> given;  // every reply given this turn, in order
    int turn = 0;                 // the test case's number of the turn being played
    int calls = 0;
    Largest largest;
    std::vector<std::string> over;  // every request past the budget

    Response complete(const Request& req, const TextFunction& on_text) override {
        const std::size_t bytes = request_bytes(req, config_);
        const int input = third(bytes);
        ++calls;
        if (input > largest.tokens) largest = Largest{input, turn};
        if (input > kBudget) {
            const std::string what = "turn " + std::to_string(turn) + ": a request to the " + role_ + " of " +
                                     std::to_string(input) + " tokens (" + std::to_string(bytes) + " bytes)";
            over.push_back(what);
            if (input > kBudget + kMargin) {
                failures_.push_back(what + ", more than the budget of " + std::to_string(kBudget) + " and its margin of " +
                                    std::to_string(kMargin));
            }
        }
        Response reply;
        if (!queue.empty()) {
            reply = std::move(queue.front());
            queue.pop_front();
        } else if (make) {
            reply = make();
        } else {
            failures_.push_back("turn " + std::to_string(turn) + ": the engine asked the " + role_ +
                                " for a reply the chronicle did not plan");
            throw ModelError("no reply planned");
        }
        reply.input_tokens = input;
        reply.output_tokens = third(reply_bytes(reply));
        if (on_text) {
            for (const Block& b : reply.content) {
                if (const auto* text = std::get_if<TextBlock>(&b); text != nullptr && !text->text.empty()) on_text(text->text);
            }
        }
        given.push_back(reply);
        return reply;
    }

private:
    std::string role_;
    AnthropicConfig config_;
    std::vector<std::string>& failures_;
};

// ---- The test case ----

std::string reply_toml(const Response& r) {
    std::string out = "{ ";
    bool first = true;
    const auto add = [&](const std::string& key, const std::string& value) {
        out += (first ? "" : ", ") + key + " = " + value;
        first = false;
    };
    for (const Block& b : r.content) {
        if (const auto* text = std::get_if<TextBlock>(&b)) add("text", toml_string(text->text));
        if (const auto* call = std::get_if<ToolCall>(&b)) {
            add("call", toml_string(call->name));
            add("args", toml_value(json::parse(call->args_json)));
        }
    }
    add("input_tokens", std::to_string(r.input_tokens));
    add("output_tokens", std::to_string(r.output_tokens));
    return out + " }";
}

struct PlayedTurn {
    const PlannedTurn* plan = nullptr;
    std::vector<Response> thinker;
    std::optional<Response> narrator;
    std::optional<Response> summary;
    int folded = 0;
    std::int64_t estimate = 0;
};

std::string test_case_toml(const std::vector<PlayedTurn>& played, const Store& store) {
    std::string out =
        "# Written by acceptance_chronicle_scale (tests/acceptance/chronicle_scale.cpp), which played this\n"
        "# chronicle in process on this copy of the V5 starter, grown to 1,000 more entities in its files,\n"
        "# with every canned reply below and its token figures, a third of the bytes of each request and\n"
        "# reply. chronicle_scale_within_budget.cmake plays it again with `mythosline test --stats`. Do not edit.\n"
        "#\n"
        "# Four sessions, each opened and closed; the session's ceiling is set out of the way, since the\n"
        "# starter's own (2,000,000 tokens in all) would stop the chronicle well before its end.\n";
    out += "seed = " + std::to_string(kSeed) + "\n";
    out += "session_tokens = " + std::to_string(kCeiling) + "\n";
    out += "context_at_most = " + std::to_string(kBudget) + "\n";
    for (const PlayedTurn& t : played) {
        const PlannedTurn& p = *t.plan;
        out += t.plan->number == 0 ? "\n[opening]\n" : "\n[[turn]]\n";
        if (p.kind == Kind::Opening && p.number != 0) out += "open = true\nresume = true\n";
        if (p.kind == Kind::Closing) out += "close = true\n";
        if (p.kind == Kind::Player) out += "player = " + toml_string(p.line) + "\n";
        out += "model = [\n";
        for (const Response& r : t.thinker) out += "  " + reply_toml(r) + ",\n";
        out += "]\n";
        if (t.narrator) out += "narrator = " + reply_toml(*t.narrator) + "\n";
        if (t.summary) out += "summary = " + reply_toml(*t.summary) + "\n";
        if (t.folded > 0) out += "folded = " + std::to_string(t.folded) + "\n";
    }

    // What the chronicle left: the night, the character, and the last record.
    out += "\n[expect]\n";
    const auto expect = [&](const std::string& entity, const std::string& value) {
        const Value* v = store.get(entity, value);
        if (v == nullptr) throw std::runtime_error("no value " + entity + "." + value);
        json j;
        if (const auto* i = std::get_if<std::int64_t>(&v->data)) j = *i;
        if (const auto* b = std::get_if<bool>(&v->data)) j = *b;
        if (const auto* s = std::get_if<std::string>(&v->data)) j = *s;
        if (const auto* r = std::get_if<Ref>(&v->data)) j = r->id;
        out += toml_string(entity + "." + value) + " = " + toml_value(j) + "\n";
    };
    expect(kChronicle, "night");
    expect(kChronicle, "scene");
    expect(kPlayer, "created");
    expect(kPlayer, "hunger");
    expect("session_record.night_" + std::to_string(kSessions), "title");
    return out;
}

// ---- Playing ----

Response thinker_reply(const Reply& r, int turn, int n) {
    Response out;
    if (!r.text.empty()) out.content.emplace_back(TextBlock{r.text});
    ToolCall call;
    call.id = "call_" + std::to_string(turn) + "_" + std::to_string(n);  // as mythosline test names them
    call.name = r.call;
    call.args_json = r.args.dump(-1, ' ', false, json::error_handler_t::replace);
    out.content.emplace_back(std::move(call));
    out.stop = StopReason::ToolUse;
    return out;
}

Response text_reply(std::string text) {
    Response out;
    out.content.emplace_back(TextBlock{std::move(text)});
    out.stop = StopReason::Finished;
    return out;
}

int run(const fs::path& starter, const fs::path& work) {
    std::vector<std::string> failures;
    const auto fail = [&](const std::string& why) { failures.push_back(why); };

    // The experience: a copy of the starter, without its own save or build files, grown.
    const fs::path root = work / "experience";
    const fs::path save = work / "save";
    fs::remove_all(work);
    fs::create_directories(root);
    fs::copy(starter, root, fs::copy_options::recursive);
    World world;
    Choices choose(kChoices);
    write_world(root, world, choose);

    const cli::CheckedExperience checked = cli::check_experience(root);
    if (!checked.runnable) {
        std::cout << "the grown experience has " << checked.problems.size() << " problems; the first: "
                  << format_problem(checked.problems.front()) << "\n";
        return 1;
    }
    const Game& game = checked.game;
    std::size_t in_files = game.entities.size();
    std::cout << "experience: " << in_files << " entities in its files (" << kPersons << " persons, " << kScenes
              << " scenes, " << kFacts << " facts, " << kPromises << " promises and " << kRulings
              << " rulings added to the starter's " << in_files - kPersons - kScenes - kFacts - kPromises - kRulings
              << ")\n";
    if (in_files < kLeastEntities) fail("only " + std::to_string(in_files) + " entities in the files");
    const std::int64_t budget = game.budget.context_tokens ? *game.budget.context_tokens : kBudget;
    if (budget != kBudget) fail("the starter's context budget is " + std::to_string(budget) + ", not 60000");

    // The plan.
    Planner planner(world, choose);
    const std::vector<PlannedTurn> plan = planner.plan();
    const Counts& counts = planner.counts();

    // The backends, one for each role, with the roles' default models and efforts.
    const cli::ChosenRoles roles = cli::default_roles();
    Measured thinker("thinker", cli::role_config("", roles.thinker), failures);
    Measured narrator("narrator", cli::role_config("", roles.narrator), failures);
    Measured summary("summary", cli::role_config("", roles.summary), failures);
    std::vector<std::string> events;  // what has happened this session, for the summaries
    int night = 1;
    summary.make = [&] {
        std::string text = "The story so far, night " + std::to_string(night) +
                           ". Isla Duncan, a pharmacist Embraced by a Tremere three winters ago, works the nights "
                           "of Edinburgh for whoever will tell her who sold her haven to the hunters.";
        std::string recent;
        for (std::size_t i = events.size(); i-- > 0;) {
            if (text.size() + recent.size() + events[i].size() > 2800) break;
            recent = " " + events[i] + recent;
        }
        return text_reply(text + recent);
    };
    ModelRoles model_roles{&thinker, &narrator, &summary};

    SessionOptions opts;
    opts.session_tokens = kCeiling;

    std::vector<PlayedTurn> played;
    std::vector<int> folds(kSessions + 1, 0);
    std::vector<int> folded_turns(kSessions + 1, 0);
    std::vector<int> session_turns(kSessions + 1, 0);
    std::int64_t largest_estimate = 0;
    using Clock = std::chrono::steady_clock;
    Clock::duration slowest = Clock::duration::zero();
    std::optional<Session> session;
    int turns = 0;

    for (const PlannedTurn& p : plan) {
        if (p.kind == Kind::Opening) {
            night = p.session;
            events.clear();
            session.reset();
            if (p.session == 1) {
                session.emplace(game, model_roles, Dice::seeded(kSeed), opts, save);
            } else {
                session.emplace(Session::resume(game, model_roles, save, opts));
            }
        }
        for (Measured* m : {&thinker, &narrator, &summary}) {
            m->turn = p.number;
            m->given.clear();
            m->queue.clear();
        }
        for (std::size_t n = 0; n < p.thinker.size(); ++n) {
            thinker.queue.push_back(thinker_reply(p.thinker[n], p.number, static_cast<int>(n + 1)));
        }
        narrator.queue.push_back(text_reply(p.narration));

        TurnResult result;
        const Clock::time_point start = Clock::now();
        if (p.kind == Kind::Opening) {
            result = session->open();
        } else if (p.kind == Kind::Closing) {
            result = session->close();
        } else {
            result = session->play_turn(kPlayer, p.line);
        }
        const Clock::duration took = Clock::now() - start;
        if (took > slowest) slowest = took;
        ++turns;
        ++session_turns[p.session];

        const std::string at = "turn " + std::to_string(p.number) + ": ";
        if (!result.notices.empty()) fail(at + "notice: " + result.notices.front().text);
        if (result.rejected_calls != 0) {
            fail(at + std::to_string(result.rejected_calls) + " calls rejected: " +
                 (result.call_results.empty() ? std::string() : result.call_results.back()));
        }
        if (!thinker.queue.empty()) fail(at + std::to_string(thinker.queue.size()) + " of the thinker's replies were not asked for");
        if (!narrator.queue.empty()) fail(at + "the narrator was not called");
        if (result.context_estimate > kBudget) {
            fail(at + "the context estimate is " + std::to_string(result.context_estimate) + " tokens, past the budget");
        }
        largest_estimate = std::max(largest_estimate, result.context_estimate);
        if (result.folded_turns > 0) {
            ++folds[p.session];
            folded_turns[p.session] += result.folded_turns;
        }

        PlayedTurn t;
        t.plan = &p;
        t.thinker = thinker.given;
        if (!narrator.given.empty()) t.narrator = narrator.given.front();
        if (!summary.given.empty()) t.summary = summary.given.front();
        t.folded = result.folded_turns;
        t.estimate = result.context_estimate;
        played.push_back(std::move(t));
        events.push_back(p.event);
    }

    // The figures.
    std::cout << "chronicle: " << turns << " turns in " << kSessions << " sessions; " << counts.moves
              << " moves between scenes, " << counts.made << " entities made, " << counts.look_words
              << " look-ups by words and " << counts.look_id << " by ID\n";
    for (int s = 1; s <= kSessions; ++s) {
        std::cout << "session " << s << ": " << session_turns[s] << " turns, " << folds[s] << " folds ("
                  << folded_turns[s] << " turns folded)\n";
        if (folds[s] == 0) fail("session " + std::to_string(s) + " never folded");
    }
    const auto show = [](const char* role, const Measured& m) {
        std::cout << "largest request to the " << role << ": " << m.largest.tokens << " tokens (turn " << m.largest.turn
                  << "; " << m.calls << " calls)\n";
    };
    show("thinker", thinker);
    show("narrator", narrator);
    show("summary", summary);
    std::cout << "largest context estimate: " << largest_estimate << " tokens; budget " << kBudget << "\n";
    std::size_t over = 0;
    for (const Measured* m : {&thinker, &narrator, &summary}) {
        for (const std::string& what : m->over) std::cout << "past the budget: " << what << "\n";
        over += m->over.size();
    }
    std::cout << over << " of " << thinker.calls + narrator.calls + summary.calls << " requests past " << kBudget
              << " tokens; the margin for a turn's own calls is " << kMargin << "\n";
    const auto tenths = std::chrono::duration_cast<std::chrono::microseconds>(slowest).count() / 100;
    std::cout << "in process: peak memory " << cli::platform::peak_memory_mb() << " MB, slowest turn " << tenths / 10
              << "." << tenths % 10 << " ms\n";

    if (turns < kLeastTurns) fail("only " + std::to_string(turns) + " turns");
    if (counts.moves < kLeastMoves) fail("only " + std::to_string(counts.moves) + " moves");
    if (counts.made < kLeastMade) fail("only " + std::to_string(counts.made) + " entities made");
    if (counts.look_words < kLeastLookWords) fail("only " + std::to_string(counts.look_words) + " look-ups by words");
    if (counts.look_id < kLeastLookId) fail("only " + std::to_string(counts.look_id) + " look-ups by ID");

    // The second part's test case.
    write_file(root / "scenes" / "tests" / "chronicle.toml", test_case_toml(played, session->store()));
    std::cout << "wrote " << (root / "scenes" / "tests" / "chronicle.toml").generic_string() << "\n";

    for (const std::string& f : failures) std::cout << "FAIL " << f << "\n";
    if (!failures.empty()) {
        std::cout << failures.size() << " failures\n";
        return 1;
    }
    std::cout << "every estimate within " << kBudget << " tokens, every request within " << kBudget + kMargin << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: acceptance_chronicle_scale <starter directory> <work directory>\n";
        return 2;
    }
    try {
        return run(fs::path(argv[1]), fs::path(argv[2]));
    } catch (const std::exception& e) {
        std::cout << "acceptance_chronicle_scale: " << e.what() << "\n";
        return 2;
    }
}
