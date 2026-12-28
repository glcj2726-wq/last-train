#pragma once
#include "app/battle_session.h"
#include <string>

namespace net {
std::string encode(const app::Request& request);
std::string encode(const app::Update& update);
std::optional<app::Request> decodeRequest(const std::string& line);
std::optional<app::Update> decodeUpdate(const std::string& line);
}
