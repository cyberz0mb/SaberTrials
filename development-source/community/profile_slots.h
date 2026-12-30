/* Local player setups. The game never executes a slot as a console script. */
#ifndef ST_PROFILE_SLOTS_H
#define ST_PROFILE_SLOTS_H

#include <array>
#include <functional>
#include <map>
#include <string>

namespace stSlots {

const int Count = 8;
const std::size_t NameBytes = 40;
using Values = std::map<std::string, std::string>;
using Get = std::function<std::string(const char *)>;
using Set = std::function<void(const char *, const std::string &)>;
using OutfitKey = std::function<std::string(const std::string &)>;

struct Profile {
    std::string id, name, modified;
    Values values;
};
enum class State { Empty, Occupied, Damaged, Inaccessible };
struct Slot {
    State state = State::Empty;
    Profile profile;
    std::string revision;
};
struct Shelf {
    std::array<Slot, Count> slots;
    int lastLoaded = -1;
};

bool validName(const std::string &name);
std::string localDate(const std::string &utc);
bool capture(const Get &get, const OutfitKey &outfitKey, Values &values, std::string &error);
bool apply(const Values &values, const OutfitKey &outfitKey, const Set &set, std::string &error);

class Store {
public:
    Store(const std::string &home, const std::string &game);
    bool scan(Shelf &shelf, std::string &error) const;
    // Each operation compares the version the user actually selected.
    bool save(int slot, const Slot &seen, const std::string &name, const Values &values, std::string &error) const;
    bool rename(int slot, const Slot &seen, const std::string &name, std::string &error) const;
    bool duplicate(int source, const Slot &sourceSeen, int destination, const Slot &destinationSeen,
                   const std::string &name, std::string &error) const;
    bool erase(int slot, const Slot &seen, std::string &error) const;
    bool load(int slot, const Slot &seen, Profile &profile, std::string &error) const;

private:
    std::string gameDir, directory, legacyGame;
};
}
#endif
