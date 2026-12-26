#pragma once

#include <string>

namespace ui {

// Adds a small "BT" button and the overlay layer to the game's window. Call on the main thread.
// Retries for about 20 seconds until the game has a window. Only the first call has an effect.
void Start(const std::string& statusLine);

}  // namespace ui
