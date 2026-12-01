#pragma once
#include <string>
#include <functional>

bool download_pkg(const char* url,
                  const std::string& theme_name,
                  std::function<void(float)> progress_cb);

void install_pkg(const std::string& theme_name);