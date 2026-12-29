// The folder the app keeps its files in: /data/PRISM now, or /data/PS5SD (the classic
// folder of an older PS5SD). /data/PRISM is the default; a console that has /data/PS5SD
// and no /data/PRISM keeps the classic folder, so its models, presets, settings and key
// stay where they are. Settings, Storage writes the choice to kDataFolderChoice, one
// word: PRISM or PS5SD.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>

namespace ps5sd {

inline constexpr const char *kDataFolderChoice = "/data/prism-data-folder.txt";
inline constexpr const char *kClassicFolder     = "PS5SD";
inline constexpr const char *kDefaultFolder     = "PRISM";

// "PRISM" or "PS5SD" (the same value data_root() is built from).
inline std::string &data_folder() {
    static std::string folder = kDefaultFolder;
    return folder;
}

inline bool data_folder_exists(const std::string & folder) {
    struct stat st {};
    return stat(("/data/" + folder).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// The folder to use at the start: the saved choice, else the classic folder when it is
// the only one there (an older install), else PRISM.
inline std::string read_data_folder_choice() {
    if (std::FILE * f = std::fopen(kDataFolderChoice, "r")) {
        char buf[64] = { 0 };
        if (std::fgets(buf, sizeof buf, f) != nullptr) {
            for (char * p = buf; *p != '\0'; p++) {
                if (*p == '\n' || *p == '\r') {
                    *p = '\0';
                    break;
                }
            }
            if (std::strcmp(buf, kDefaultFolder) == 0 || std::strcmp(buf, kClassicFolder) == 0) {
                std::fclose(f);
                return buf;
            }
        }
        std::fclose(f);
    }
    if (!data_folder_exists(kDefaultFolder) && data_folder_exists(kClassicFolder)) {
        return kClassicFolder;
    }
    return kDefaultFolder;
}

// The root once, at the first use (before main's own work): "/data/PRISM" or "/data/PS5SD".
inline const std::string &data_root() {
    static const std::string root = [] {
        data_folder() = read_data_folder_choice();
        return "/data/" + data_folder();
    }();
    return root;
}

// The app's folder on a drive: /data/PRISM on the console, <mnt>/ext1/PRISM on a drive.
inline std::string data_root_on(const std::string & parent, const std::string & id) {
    (void) data_root();
    return parent + "/" + id + "/" + data_folder();
}

// Keeps the choice (Settings, Storage): true and the next start uses it; false and error says why.
inline bool write_data_folder_choice(const std::string & folder, std::string & error) {
    if (folder != kDefaultFolder && folder != kClassicFolder) {
        error = std::string("the folder is ") + kDefaultFolder + " or " + kClassicFolder;
        return false;
    }
    std::FILE * f = std::fopen(kDataFolderChoice, "w");
    if (f == nullptr) {
        error = "cannot write " + std::string(kDataFolderChoice);
        return false;
    }
    std::fprintf(f, "%s\n", folder.c_str());
    std::fclose(f);
    return true;
}

}  // namespace ps5sd
