// (1.4.2, "mostrar uma pasta") Windows' listing of one folder for the home (home_folder.h): names,
// kinds and dates only, without opening any file (one kept in the cloud would be downloaded).
#pragma once
#include <string>
#include <vector>

#include "../core/home_folder.h"

bool list_folder_win(const std::string& dir, std::vector<home_folder::Entry>& out);
