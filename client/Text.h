// Every word the player sees, in both languages.
#pragma once
#include <string>
#include "gc/World.h"

namespace text {

enum class Lang { Ar, En };
inline Lang lang = Lang::Ar;
inline std::string pick(const char* ar, const char* en) { return lang == Lang::Ar ? ar : en; }
inline const std::string& pick(const std::string& ar, const std::string& en) { return lang == Lang::Ar ? ar : en; }

inline std::string number(long long v) {
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return (v < 0 ? "-" : "") + s;
}
inline std::string money(gc::Money m) { return number(m / gc::kCredit); }
inline std::string fixed(float v, int digits = 1) { char b[32]; std::snprintf(b, sizeof b, "%.*f", digits, static_cast<double>(v)); return b; }
inline std::string clock(float seconds) { const int s = static_cast<int>(seconds); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return b; }
inline std::string seconds(float v) { return fixed(v, 0) + pick(" ث", " s"); }

inline std::string result(gc::Result r) {
    using gc::Result;
    switch (r) {
    case Result::Ok: return "";
    case Result::GameOver: return pick("انتهت المعركة", "The battle is over");
    case Result::NotYours: return pick("هذا ليس تابعًا لك", "That is not yours");
    case Result::BadTarget: return pick("هدف غير صالح", "Invalid target");
    case Result::NotVisible: return pick("الهدف خارج الرؤية", "The target is out of sight");
    case Result::NoFunds: return pick("الرصيد غير كافٍ", "Not enough credits");
    case Result::NeedsBuilding: return pick("يتطلب مبنى آخر أولًا", "Requires another building first");
    case Result::NeedsTech: return pick("يتطلب مستوى أعلى", "Requires a higher level");
    case Result::BadPlacement: return pick("الموقع غير صالح للبناء", "You cannot build here");
    case Result::TooFar: return pick("بعيد جدًا عن قاعدتك", "Too far from your base");
    case Result::QueueFull: return pick("طابور الإنتاج ممتلئ", "The production queue is full");
    case Result::Busy: return pick("الطاقم مشغول حاليًا", "The crew is busy");
    case Result::Unreachable: return pick("لا يوجد طريق إلى هناك", "There is no way there");
    case Result::NeedsWell: return pick("توضع محطة السحب على بئر نفط", "A pumping station goes on an oil well");
    case Result::NeedsUnit: return pick("أرسل وحدة إلى البئر أولًا", "Send a unit to the well first");
    case Result::NeedsPad: return pick("لا مكان خاليًا في قاعدة جوية", "No free place at an air base");
    case Result::WrongWeapon: return pick("سلاحها لا يصيب هذا الهدف", "Their weapon cannot hit that target");
    case Result::NeedsCoast: return pick("يُبنى على الساحل قرب قاعدتك أو مدينة ساحلية لك", "Goes on the coast near your base or a coastal city of yours");
    case Result::NeedsShipyard: return pick("لا يوجد حوض سفن لك على هذا البحر", "You have no shipyard on this sea");
    case Result::NoRoom: return pick("لا مكان كافيًا على السفينة", "Not enough room on board");
    case Result::NotAllowed: return pick("غير متاح في هذه المهمة", "Not part of this mission");
    case Result::Occupied: return pick("المكان مشغول: اترك ممرًا بين المباني", "Occupied: leave a lane between buildings");
    case Result::OnRoad: return pick("الطريق يجب أن يبقى مفتوحًا", "The road has to stay open");
    case Result::TooSteep: return pick("المنحدر أشد من أن يُسوّى", "Too steep to be levelled");
    case Result::NoAccess: return pick("لا طريق للمركبات إلى هذا المكان", "Vehicles cannot get there");
    case Result::InCity: return pick("داخل الأحياء السكنية: ابنِ حول المدينة", "Among the houses: build around the city");
    case Result::KeepWell: return pick("المكان محجوز لبئر النفط", "Kept free for the oil well");
    case Result::CityDown: return pick("المدينة تحت النار: البناء حولها متوقف حتى تتعافى", "The city is under fire: no building around it until it recovers");
    case Result::NeedsHq: return pick("طوّر مقر القيادة إلى مستواك الحالي أولًا", "Raise headquarters to your present level first");
    case Result::TopLevel: return pick("هذا أعلى مستوى", "This is the highest level");
    case Result::Invalid: return pick("أمر غير صالح", "Invalid order");
    }
    return "";
}

inline std::string about(gc::UnitType t) {
    using gc::UnitType;
    switch (t) {
    case UnitType::Rifle: return pick("رخيصة، تسيطر على المدن وتصعد الجبال", "Cheap. Takes cities, crosses mountains");
    case UnitType::AntiTank: return pick("صواريخ فعالة ضد المدرعات الثقيلة", "Missiles that hurt heavy armour");
    case UnitType::Recon: return pick("الأسرع والأبعد رؤية، درعها ضعيف", "Fastest, sees furthest, thin armour");
    case UnitType::Ifv: return pick("مدفع آلي ممتاز ضد المشاة والخفيف", "Autocannon, best against infantry");
    case UnitType::Mbt: return pick("قوة الهجوم الرئيسية، درع أمامي سميك", "Main striking force, thick front armour");
    case UnitType::Artillery: return pick("قصف بعيد، ضعيفة عن قرب", "Long range fire, helpless up close");
    case UnitType::Tanker: return pick("ينقل النفط من محطات السحب إلى المصفاة", "Carries oil from stations to the refinery");
    case UnitType::AntiAir: return pick("صواريخ ضد الطائرات فقط، ترافق الجيش", "Missiles against aircraft only, moves with the army");
    case UnitType::Helicopter: return pick("تصطاد الدبابات، 8 صواريخ ثم تعود", "Hunts tanks, 8 missiles, then returns");
    case UnitType::Fighter: return pick("تعترض الطائرات وتقلع وحدها عند الخطر", "Intercepts aircraft, takes off on its own");
    case UnitType::Bomber: return pick("قنبلتان ثقيلتان على المباني والمدرعات", "Two heavy bombs for buildings and armour");
    case UnitType::PatrolBoat: return pick("سريع ورخيص، يكشف الغواصات", "Fast and cheap, detects submarines");
    case UnitType::Frigate: return pick("صواريخ ضد السفن والطائرات والغواصات", "Missiles for ships, aircraft and submarines");
    case UnitType::Destroyer: return pick("مدافع بعيدة تقصف الساحل والسفن", "Long guns for the shore and for ships");
    case UnitType::Submarine: return pick("خفية، طوربيدات ضد السفن فقط", "Unseen, torpedoes against ships only");
    case UnitType::Scout: return pick("رؤية واسعة وسرعة على الأقدام", "Fast infantry with wide vision");
    case UnitType::LightTank: return pick("سريعة للمناورة والالتفاف", "Fast flanking tank");
    case UnitType::HeavyTank: return pick("قوة نيران ودرع ثقيل بطيء", "Slow, heavily armoured assault tank");
    case UnitType::Rockets: return pick("ثلاث قذائف تغطي منطقة", "Three rockets cover an area");
    case UnitType::Drone: return pick("تراقب وتحوم وتكشف الغواصات", "Hovering scout with sonar");
    case UnitType::Ucav: return pick("تضرب بصواريخ من الجو", "Unmanned missile strikes");
    case UnitType::Sentinel: return pick("مشاة بدروع آلية ومدافع سريعة", "Powered infantry with rapid fire");
    case UnitType::Walker: return pick("درع ثقيل ومدفع بعيد المدى", "Heavy walker with a long gun");
    case UnitType::Lance: return pick("تحتاج راصداً وحماية قريبة", "Needs a spotter and close escort");
    case UnitType::Lift: return pick("تنقل ستة مشاة أو ما يعادلها", "Airlifts six squads or equivalent");
    case UnitType::Watch: return pick("مراقبة جوية وبحرية بعيدة", "Long-range air and sea patrol");
    case UnitType::ScoutDrone: return pick("استطلاع جوي بلا تسليح، تعود للتزود بالوقود", "Unarmed aerial scout. Returns to refuel.");
    case UnitType::SeaDrone: return pick("تمسح الساحل وتكشف الغواصات دون تسليح", "Unarmed coastal scout with sonar.");
    case UnitType::Extractor: return pick("تسحب النفط من أي بئر حرة وتبيعه وحدها", "Draws oil at any free well and sells it");
    case UnitType::LandingShip: return pick("تنقل القوات وتنزلها على الساحل", "Carries troops and lands them on a shore");
    default: return "";
    }
}
inline std::string about(gc::BuildingType t) {
    using gc::BuildingType;
    switch (t) {
    case BuildingType::Hq: return pick("خسارته تعني خسارة المعركة", "Lose it and you lose the battle");
    case BuildingType::Power: return pick("تغذي المباني والأبراج بالكهرباء", "Feeds buildings and turrets");
    case BuildingType::Barracks: return pick("تدرب وحدات المشاة", "Trains infantry");
    case BuildingType::Factory: return pick("ينتج المركبات والدبابات والمدفعية", "Builds vehicles, tanks and artillery");
    case BuildingType::Logistics: return pick("دخل ثابت كل ثانية", "Steady income every second");
    case BuildingType::Radar: return pick("كشف واسع وتشويش صاروخي من المستوى 5", "Wide view, missile jamming at level 5");
    case BuildingType::Research: return pick("منه ترتقي إلى المستويات الأعلى حتى السابع", "Takes you to the higher levels, up to the seventh");
    case BuildingType::Repair: return pick("يصلح المركبات القريبة منه", "Repairs vehicles nearby");
    case BuildingType::Turret: return pick("مدفع دفاعي يحتاج إلى الكهرباء", "Defensive gun, needs power");
    case BuildingType::OilPump: return pick("توضع على بئر نفط قربها إحدى وحداتك", "Goes on a well with one of your units near");
    case BuildingType::Refinery: return pick("تبيع النفط، ومعها آلة سحب وصهريج", "Sells oil; an extractor and a tanker free");
    case BuildingType::AirBase: return pick("مدرج وأربعة مواقف للوقود والذخيرة", "Runway and four places to refuel and rearm");
    case BuildingType::Sam: return pick("دفاع جوي واعتراض صواريخ من المستوى 6", "Air defence, missile interception at level 6");
    case BuildingType::Shipyard: return pick("يبني السفن ويصلحها، على الساحل فقط", "Builds and repairs ships, on the coast only");
    default: return "";
    }
}
inline std::string field(const gc::OilField& f) {
    return lang == Lang::Ar ? (f.gas ? "حقل غاز " : "حقل ") + f.nameAr : f.nameEn + (f.gas ? " gas field" : " oil field");
}
inline std::string force(gc::PlayerId p) {
    return p == 0 ? pick("قواتك", "Your forces") : p == 1 ? pick("القوة القرمزية", "Crimson Force") : pick("محايدة", "Neutral");
}

inline std::string level(int n) { return pick("المستوى ", "Level ") + std::to_string(n); }
// What a level brings besides new types and better figures.
inline std::string perk(int n) {
    switch (n) {
    case 1: return pick("البداية: القاعدة والمشاة والمركبات والنفط", "The beginning: base, infantry, vehicles and oil");
    case 2: return pick("البناء أبعد عن القاعدة", "Building further from the base");
    case gc::kMendLevel: return pick("القوات تصلح نفسها حين تبتعد عن القتال", "Units patch themselves up away from the fighting");
    case gc::kLineLevel: return pick("خط إنتاج ثانٍ: وحدتان في وقت واحد", "A second line: two units at the same time");
    case gc::kGuardLevel: return pick("حماية نشطة للآليات من الصواريخ، ودروع للمشاة ضد الرصاص", "Active protection against missiles, body armour against bullets");
    case gc::kOpticsLevel: return pick("مدى أبعد ورؤية أبعد للقوات", "Units see and shoot further");
    case gc::kWatchLevel: return pick("خط إنتاج ثالث، والمقر يرى كل المدن من الفضاء", "A third line, and headquarters see every city from space");
    default: return "";
    }
}

}  // namespace text
