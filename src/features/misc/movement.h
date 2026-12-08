#pragma once

namespace vsp::movement {

struct settings {
    bool bhop = false;
    int key = 0x20;
    int mode = 0;
};

settings& cfg();

bool install();

void tick( bool menuopen );

}
