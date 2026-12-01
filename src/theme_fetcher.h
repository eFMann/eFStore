#pragma once
#include <vector>
#include <string>

struct Theme {
    std::string name;
    std::string preview_url;
    std::string vikingfile_url;
    std::string onefile_url;
};

std::vector<Theme> fetch_themes();