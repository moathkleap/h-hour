// The campaign screen of the main menu: the missions, where they take place, what they ask for and
// the stars won so far. It only chooses; World judges the mission itself.
#pragma once
#include <string>
#include "Storage.h"
#include "Ui.h"
#include "gc/Mission.h"

class CampaignScreen {
public:
    enum class Choice { None, Start, Back };

    CampaignScreen(const gc::Campaign& campaign, const gc::Map& map) : campaign_(campaign), map_(map) {}
    // Shows this mission; without a name the first that has not been won. `after`: the one that follows it, if it is open.
    void open(const Progress& p, const std::string& id = "", bool after = false);
    Choice draw(Ui& ui, Input& in, const Texture2D& country, float time);
    const gc::MissionDef& chosen() const { return campaign_.missions[chosen_]; }
    bool unlocked(size_t i) const { return i == 0 || progress_.won(campaign_.missions[i - 1].id) || progress_.won(campaign_.missions[i].id); }
    int most() const { return static_cast<int>(campaign_.missions.size()) * 3; }
    gc::Difficulty level = gc::Difficulty::Normal;

private:
    Choice drawLow(Ui& ui, Input& in, const Texture2D& country, float time);  // on a phone
    void drawMap(Ui& ui, const Texture2D& country, Rectangle r, float time) const;
    const gc::Campaign& campaign_;
    const gc::Map& map_;
    Progress progress_;
    size_t chosen_ = 0;
};
