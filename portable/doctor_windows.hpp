// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: what only Windows can tell Convolver Doctor (doctor.hpp): the
// registry, the computer, and the folders hosts scan, as this account sees
// them. Windows only.
#pragma once
#include "doctor.hpp"
#include <memory>
#include <string>

namespace convolver::doctor {

[[nodiscard]] std::unique_ptr<Registry> windows_registry();
[[nodiscard]] Computer this_computer(const Registry& registry);
[[nodiscard]] Places this_account_places(const Computer& computer);
// "2026-12-24 12:05", local time.
[[nodiscard]] std::string local_now();
// UTF-8 and UTF-16, for the window.
[[nodiscard]] std::wstring wide(std::string_view text);
[[nodiscard]] std::string narrow(std::wstring_view text);

} // namespace convolver::doctor
