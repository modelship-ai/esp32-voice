#pragma once

// The page's password as it is stored: a random salt and a slow hash, never the password itself.

#include <string>

namespace admin {

// What to store for password, or an empty string when hashing fails.
std::string password_record(const std::string &password);
// Whether password is the one record was made from.
bool password_matches(const std::string &record, const std::string &password);

}  // namespace admin
