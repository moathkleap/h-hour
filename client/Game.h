// One battle as the player experiences it: camera, selection, orders and the heads-up display.
// All changes to the battle go through World::execute(), exactly like the computer opponent's.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "Audio.h"
#include "Render.h"
#include "Storage.h"
#include "Text.h"
#include "Ui.h"
#include "gc/Ai.h"
#include "gc/View.h"
#include "net/Client.h"

class Game {
public:
    enum class Exit { None, Menu, Again, Next };  // Next: on to the campaign screen; Again in a match online: back to the room

    Game(const gc::GameData& data, const gc::Map& map, Renderer& renderer, Ui& ui, Input& in, Audio& audio, Storage& files, const gc::Campaign& campaign);
    void start(gc::Difficulty d, uint64_t seed);
    void begin(const gc::MissionDef& m, gc::Difficulty d, uint64_t seed);
    const gc::MissionDef* mission() const { return world_->mission(); }
    bool won() const { return world_->won(me_); }
    void join(net::Client& line);                   // a match on a server has begun, or is entered again
    bool online() const { return line_ != nullptr; }
    void idle();                                    // the window is minimised: the match goes on
    bool resume(const std::string& saved);  // false, and nothing changes, if the file is damaged
    void leave();  // the app goes to the background: the battle is saved and waits
    Exit frame(float dt, float realDt);  // reads input, advances the battle and draws everything

    gc::Difficulty difficulty() const { return difficulty_; }
    void simulate(float seconds);  // scripts only: run the battle without drawing
    bool locate(const std::string& where, Vector2& out) const;
    void command(const std::string& verb, const std::vector<std::string>& args);
    double metric(const std::string& name) const;
    static bool compare(double have, const std::string& op, double want);
    int failures = 0;
    static inline int alertInterval = 30;
    static inline int reportsMode = 0;  // all, major, muted
    static inline int cinema = 2;  // the event camera: 0 off, 1 in the small window, 2 fills the screen for a moment

private:
    static constexpr float kNearest = 11, kFurthest = 560, kTactical = 78;  // camera distances; beyond kTactical units become markers
    static constexpr Color kOil{255, 178, 62, 255};

    gc::PlayerId me_ = 0;
    struct Message { std::string text; Color color; float age; };
    struct Pulse { gc::Vec2 at; Color color; float age; };

    void enter(bool restored);              // everything around the battle itself starts afresh
    void save(bool automatic);
    void loadNewest();
    bool pictureRow(Rectangle r);
    void keepSettings() const;
    std::string clientState(const std::string* from);
    void hear(const gc::Event& e);
    Audio::Scene scene() const;
    void greet();                            // the selection answers, by what it is
    void confirm(synth::Cue order);          // a voice repeats the order, unless one has just spoken
    synth::Cue answer(const gc::Command& c) const;

    // input
    void moveCamera(float dt);
    void battlefieldInput();
    void selectAt(Vector2 m, bool add, bool twice);
    void selectBox(Rectangle r, bool add);
    void orderAt(gc::Vec2 at, gc::EntityId enemy, bool attackMove);
    void hotkeys();
    void aim(gc::Vec2 ground, bool onMap);  // for the building being placed
    bool place();
    void act(Vector2 m);
    bool overInterface() const;
    void lookAt(gc::Vec2 p) { rig_.target = {p.x, 0, p.y}; }

    // simulation
    void tick();
    void send(const gc::Command& c);
    void build(gc::BuildingType t);
    void train(gc::UnitType t);
    void untrain(gc::UnitType t);
    void research();
    void upgrade(const gc::Building& b, bool off);
    const gc::Building* producer(gc::UnitType t, gc::Result* why = nullptr) const;  // where the next one of this type is made
    int mostLevel(gc::BuildingType t) const;     // of one's own finished buildings of a type; 0: there is none
    gc::Command to(gc::CommandType t) const;

    // plans (GamePlan.cpp)
    struct Draft {
        std::vector<gc::EntityId> units;
        std::vector<gc::Stage> stages;
        bool home = false;
        uint8_t from = 0;                       // stages before this one are over
        gc::StageType tool = gc::StageType::Move;
        int pick = -1;                          // the one whose conditions are shown
    };
    enum class Doing : uint8_t { Moving, Fighting, Waiting, Ready };
    std::vector<gc::EntityId> planners() const;  // those of the selection that can be given a plan
    const gc::Plan* sharedPlan() const;
    void openPlan();
    void addStage(gc::Vec2 at, gc::EntityId enemy);
    void sendPlan();
    void quickStage(gc::Vec2 at, gc::EntityId enemy, bool attack);
    void drawPlanner();
    void drawPlans();
    void drawStages(const std::vector<gc::Stage>& stages, size_t now, bool home, gc::Vec2 back, gc::Vec2 from);
    Rectangle planBox() const;
    Doing doing(const gc::Unit& u) const;
    static Color toneFor(Doing d);
    std::string groupLine() const;               // how many of the selection move, fight, wait
    std::string planLine(const gc::Plan& p) const;

    // drawing
    void drawMarks(float alpha);
    void drawOverlay(float alpha);
    void drawTopBar();
    void drawSidebar();
    void drawMinimap(Rectangle r);
    void drawSelection();
    void drawMessages(float dt);
    Exit drawMenus();
    float side() const { return in_.touch ? 276.0f : 300.0f; }  // width of the side panel
    Rectangle panelBox() const;                                 // where the selection is described
    int buildTile(gc::BuildingType t, Rectangle r);
    int trainTile(gc::UnitType t, Rectangle r);
    void techTile(Rectangle r);
    void about(gc::BuildingType t);  // fills the lines of information
    void about(gc::UnitType t);
    void aboutTech();
    std::vector<std::string> gains(const gc::Building& b) const;  // what its next level brings
    void drawUpgrade(const gc::Building& b, Rectangle above);     // the card over the button
    void drawLevels();                                           // the window with all seven
    Rectangle levelsBox() const;
    bool levels_ = false, specialist_ = false;
    bool arsenal_ = false, inspecting_ = false, spin_ = true;
    bool facilities_ = false;
    gc::BuildingType facility_ = gc::BuildingType::Hq;
    int facilityLevel_ = 1;
    void drawFacilities(Rectangle box);
    float previewYaw_ = 0;
    void drawInspection(Rectangle box);
    int firstRow_ = 0, batch_ = 1, choiceLevel_ = 1;
    gc::UnitType choice_ = gc::UnitType::Rifle;
    void drawArsenal(Rectangle box);
    int model_ = 0;
    int modelFor(gc::UnitType type) const;
    void modelButton(Rectangle r);
    gc::EntityId upgradeArmed_ = 0;         // touch: the first tap explains, the second one orders

    // phones and tablets (GameTouch.cpp)
    static constexpr float kColumn = 86;    // width of the buttons at the edge
    void touchCamera();
    void touchField();
    void tapAt(Vector2 m, bool twice);
    void suggest();                         // a first place for the building being placed
    void gather(int kind);                  // selects the whole army on the ground, all aircraft or the fleet
    void goTo(gc::Vec2 p);                  // looks there from near by
    void toggleCountry();                   // the view of the whole country, and back
    std::string touchHint() const;          // what a tap would order the selection to do
    bool chip(const std::string& name, const std::string& caption, int slot, const Texture2D* icon = nullptr, int count = 0, bool on = false);
    void drawSmallBar();
    void drawSmallSide();
    void drawTouch();
    void drawCard(Rectangle beside);
    int tile(const std::string& name, Rectangle r, const Texture2D& icon, const std::string& price, bool available, float progress, int count);

    // missions (GameMission.cpp)
    struct Glide { gc::Vec2 from, to; float age = 0; };
    gc::Vec2 home() const;
    void openingView();
    void glide(float dt);
    void drawGlide();
    void missionNews(const gc::Event& e);
    float drawGoals(float x, float y, float wide, float size);
    void drawObjectives();
    void drawGoalMarks(bool ground);
    void drawTheatre();
    void drawForce();
    Exit drawMissionEnd();
    int longTexts(const gc::Campaign& c);

    // what happens far from the player's eyes (GameCinema.cpp)
    enum class News : uint8_t { Attack, Assault, Battle, City, CityLost, Lost, Razed, Raid, Arrival, Finale };
    enum Force { Foot, Rockets, Wheels, Tanks, Guns, Rotors, Jets, Fleet, kForces };
    struct Report {                          // the small window with a live picture
        News what = News::Attack;
        gc::Vec2 at;
        std::string title, text;
        std::array<int, kForces> seen{};     // attackers in sight
        int severity = 1;
        bool hq = false, responding = false;
        std::string bearing, victim;
        int strength = 0;
        float began = 0, last = 0, looked = 0;  // battle time; how long the player has been looking there
        float yaw = 0;
        bool base = false, big = false;
    };
    struct Shot { News what; gc::Vec2 at; std::string title, text; float yaw, age = 0, life = 4.6f; bool good = false; };  // fills the screen
    void attacked(const gc::Event& e);
    void size(Report& r) const;                    // counts and names the attackers
    void cover(News what, gc::Vec2 at, const std::string& title, const std::string& text, bool great = true);  // shows it, if this is the moment; what is not great never fills the screen
    void watchNews(const gc::Event& e);
    void watchField();                             // once a second: how the attacks go on, and whether a great battle begins
    bool calm() const;                             // the player is not in the middle of an order
    bool looking(gc::Vec2 at) const;
    int defenders(gc::Vec2 at) const;
    gc::Vec2 middle(gc::Vec2 at) const;
    CameraRig framed(gc::Vec2 at, float distance, float yaw, float pitch) const;  // so that no mountain stands in the way
    CameraRig shotRig() const;
    void markSides(gc::Vec2 at);
    void updateNews(float dt);
    void glanceAtNews(float dt);
    void drawReports();
    void drawShot();
    std::string placeOf(gc::Vec2 at) const;
    bool cameraButton(Rectangle r);
    const CameraRig& eye() const { return shot_ ? shotEye_ : rig_; }

    // cities and land for building (GameCity.cpp)
    static std::string districtName(gc::District d);
    static Color readyColor(float ready);
    int cityAt(Vector2 m) const;             // number of the site, or -1
    void drawCity();                         // the window with its state
    void watchCities();
    void drawLand();
    std::vector<std::pair<std::string, Color>> placeWords() const;
    void finale(gc::Vec2 at, gc::PlayerId whose);

    // a match online (GameOnline.cpp)
    void offline();                         // the next battle is fought on this computer
    bool advance();                         // the next twentieth of a second, worked out here or told by the server
    void follow(float dt);
    void hearLine();
    void tryAgain();                           // when the connection is gone: every few seconds
    std::string who(gc::PlayerId p) const;
    bool halted() const { return paused_ && !line_; }  // a match online waits for nobody
    void drawPlayers();
    void drawLine();
    Exit drawOnlineMenu();
    Exit drawOnlineEnd();

    // queries
    bool groundAt(Vector2 m, gc::Vec2& out) const;
    gc::EntityId entityAt(Vector2 m, bool own, bool enemy) const;
    Vector2 screen(gc::Vec2 p, float lift = 0) const;
    Vector2 screen(const gc::Unit& u, float lift) const;             // where it is drawn, aircraft at their height
    std::vector<gc::EntityId> selectedUnits() const;
    const gc::Building* selectedBuilding() const;                   // if it is a single one
    std::vector<const gc::Building*> selectedBuildings() const;
    void pickProducers();                                           // selects everything that can have a rally point
    const gc::Building* hq(gc::PlayerId p) const;
    int unitCount(gc::PlayerId p) const;
    std::vector<gc::EntityId> tankers() const;                      // those in the selection that carry oil
    std::vector<gc::EntityId> machines() const;                     // of these the extractors, which draw it themselves
    bool worked(size_t well) const;                                 // one of the player's extractors has it
    std::vector<gc::EntityId> aircraft() const;                     // likewise
    std::vector<gc::EntityId> ships(bool loaded = false) const;     // likewise; loaded: only those with troops on board
    bool carryOut(const gc::Command& c, gc::Vec2 at, Color mark);   // gives the order, with sound and mark, or says why not
    std::string activity(const gc::Unit& u) const;                  // what it is doing, in words
    void watchSky();
    enum class WellState { Free, Mine, Theirs };
    gc::PlayerId wellOwner(const gc::Well& w) const;                // nobody if it is free, as far as the player knows
    WellState wellState(const gc::Well& w) const;                   // as far as the player knows
    int siteCount(gc::PlayerId p) const;
    void say(const std::string& s, Color c);
    void fail(gc::Result r);

    const gc::GameData& data_;
    const gc::Map& map_;
    Renderer& render_;
    Ui& ui_;
    Input& in_;
    Audio& audio_;
    Storage& files_;
    const gc::Campaign& campaign_;
    std::optional<Glide> glide_;
    Rectangle goalsBox_{}, newsBox_{};  // where the objectives and the messages stand
    float goalsHeight_ = 60, goalsUntil_ = 0;  // battle time at which the list folds up by itself on a phone
    bool goalsOpen_ = true, newBest_ = false;
    std::unique_ptr<gc::World> world_;
    std::unique_ptr<gc::AiPlayer> ai_, pilot_;  // pilot_ plays the human side in test scripts only
    net::Client* line_ = nullptr;                  // the connection, in a match online
    std::unique_ptr<gc::ViewReader> reader_;
    net::Opening opening_;
    enum class Seat : uint8_t { Here, Away, Computer, Left };
    std::array<Seat, gc::World::kMaxPlayers> seats_{};
    bool starved_ = true, seen_ = false, giveUp_ = false, goingUp_ = false;  // nothing to show yet; the first view has come; asked to confirm
    double retry_ = 0;
    Rectangle playersBox_{};
    std::vector<gc::PlayerId> owners_;             // site owners before the last tick
    gc::Difficulty difficulty_ = gc::Difficulty::Normal;

    CameraRig rig_, tactical_;
    Camera3D camera_{};
    float want_ = 34;
    bool country_ = false;
    std::set<gc::EntityId> selected_;
    gc::EntityId inspected_ = 0, hovered_ = 0;
    std::string homeCity_ = "riyadh";        // other cities in test scripts only
    int city_ = -1;                          // the city whose window is open
    std::vector<Rectangle> plates_;          // where the names of the cities stand
    std::vector<uint8_t> cityNews_;          // what was last said about each: 0 all well, 1 under pressure, 2 services stopped
    std::vector<Renderer::Cell> land_;       // the ground around the building being placed
    int landX_ = -1, landY_ = -1;
    gc::BuildingType landType_ = gc::BuildingType::Count;
    double landTime_ = -10;
    std::pair<gc::Vec2, gc::PlayerId> fallen_{{}, gc::kNeutral};  // the headquarters that fell last
    float fallenAt_ = -100;                  // battle time
    std::array<std::vector<gc::EntityId>, 10> groups_;
    std::optional<Draft> draft_;             // the plan being drawn up
    std::optional<gc::BuildingType> placing_;
    int placeX_ = 0, placeY_ = 0;
    gc::Result placeResult_ = gc::Result::Ok;
    bool ordered_ = false;  // the button held down on the minimap has given an order and must not move the view
    bool attackMove_ = false, landing_ = false, dragging_ = false, panning_ = false, paused_ = false, reveal_ = false, sellArmed_ = false, soldOil_ = false;
    Vector2 dragFrom_{};
    bool field_ = false, carrying_ = false, rallying_ = false, boxing_ = false;  // touch: this gesture began on the battlefield, or on the building being placed; the next tap is a rally point, the next stroke a box
    gc::Vec2 ghost_;                         // touch: where the building being placed stands
    Vector2 grip_{};                         // and how far the finger is from its middle
    std::vector<Rectangle> touchBoxes_;      // touch: interface that comes and goes, as drawn last
    std::string card_;                       // touch: the tile whose details are open
    int tab_ = 0;                            // touch: buildings, army, aircraft, fleet
    size_t hinted_ = 0;                      // touch: the selection whose hint is on the screen
    double hintSince_ = 0;
    double lastClick_ = -1, lastGroupKey_ = -1;
    Vector2 lastClickAt_{-100, -100};
    int lastGroup_ = -1;
    float speed_ = 1, clock_ = 0, alpha_ = 0, frameMs_ = 16, lastAlarm_ = -100;
    double time_ = 0;
    gc::Vec2 alarm_;
    std::map<const gc::Site*, float> alarmed_;  // when an attack near each city was last reported
    float saved_ = 0;                        // battle time of the last automatic save
    float fighting_ = 0;                     // rises with shots the player can see, falls in quiet
    double greeted_ = -10, spoken_ = -10;    // when the selection last answered, and a voice last confirmed
    int fatigue_ = 0;                        // answers given one after the other become quieter
    float chatter_ = 0;                      // battle time of the next voices on the radio
    std::vector<Report> reports_;            // the newest first
    std::optional<Shot> shot_;
    CameraRig shotEye_;
    std::vector<std::pair<gc::Vec2, float>> shunned_, covered_;  // places whose window was closed, places shown lately; until when
    float lastShot_ = -100, lastSmall_ = -100, wait_ = 60;  // battle time of the last one, and of the last of any size; at least so long until the next
    double lastDeed_ = -10;                  // when a key or button was last pressed
    float glanceAge_ = 1;
    bool glanced_ = false;
    Rectangle reportBox_{};
    float lastSale_ = -100;
    float lastStray_ = -100;                 // last warning about aircraft that have nowhere to land
    bool raided_ = false;                    // enemy aircraft have been seen
    bool fleetSeen_ = false;                 // so have enemy ships
    float lastLanding_ = -100;
    gc::Money sold_ = 0;
    std::vector<Message> messages_;
    std::vector<Pulse> pulses_;
    std::string infoTitle_, infoLine_, infoText_, infoMore_, infoFlight_, infoNeed_;
};
