// The differences between a computer and a phone, in one place.
#pragma once
#include <string>
#include <vector>

namespace device {
#ifdef __ANDROID__
constexpr bool kPhone = true;   // or a tablet
#else
constexpr bool kPhone = false;
#endif
bool enterOwnFolder();                          // the folder with data/ becomes the current one; false if the files cannot be had
float dotsPerInch();                            // of the screen; phones only
std::vector<std::string> fonts(bool bold);      // files to try, the best first
std::vector<std::string> latinFonts(bool bold); // for a font with Arabic letters only; empty where one font has both

// The whole screen held sideways, in pixels, and what a camera takes from its two ends. Phones only.
struct Screen { int width = 0, height = 0; float cutLeft = 0, cutRight = 0; };
Screen screen();

struct Finger { enum Phase { Down, Move, Up, Cancel } phase; int id; float x, y; };
std::vector<Finger> takeFingers();              // what the fingers did since the last call, in pixels of the picture
void sound(bool on);                            // silences the loudspeaker while the app is in the background
// Asks for a line of text with the phone's keyboard; `plain` for codes and addresses. The answer comes later, once.
void ask(const std::string& title, const std::string& value, int letters, bool plain);
bool takeAnswer(std::string& text);
}  // namespace device
