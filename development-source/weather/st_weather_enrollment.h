#pragma once
#include "../accounts/account.h"

namespace stWeatherEnrollment {
bool available();
std::string session();
staccount::Response send(const staccount::Job &);
}
