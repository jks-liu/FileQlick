#pragma once
#include "server.h"

namespace fq {
int run_window(HINSTANCE instance, Language language, std::unique_ptr<ShareServer> server);
}
