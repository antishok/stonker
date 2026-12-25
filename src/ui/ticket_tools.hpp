#pragma once
#include <algorithm>
#include <string>
#include <vector>
// Test the translated character so non-Latin keyboard layouts keep their own input.
inline bool startsTicker(unsigned ch, bool modified, bool editing, bool locked) {
    return !modified && !editing && !locked &&
           ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'));
}
struct Recent {
    std::vector<string> items;
    void remember(std::string sym) {
        items.erase(std::remove(items.begin(), items.end(), sym), items.end());
        items.insert(items.begin(), sym);
        if (items.size() > 20)
            items.resize(20);
    }
    std::vector<string> matches(const std::string &prefix) const {
        std::vector<string> result;
        for (const auto &s : items)
            if (s.rfind(prefix, 0) == 0)
                result.push_back(s);
        return result;
    }
    std::string complete(std::string prefix) const {
        if (prefix.empty())
            return "";
        for (const auto &s : items)
            if (s == prefix)
                return prefix;
        for (const auto &s : items)
            if (s.rfind(prefix, 0) == 0)
                return s;
        return prefix;
    }
};
inline std::vector<string> destinations(std::string venues, std::string current) {
    std::vector<string> list = {"ISLAND", "ARCA"};
    auto add = [&](std::string s) {
        if (!s.empty() && s != "SMART" &&
            s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.") == std::string::npos &&
            std::find(list.begin(), list.end(), s) == list.end())
            list.push_back(s);
    };
    if (venues.empty())
        venues = "NYSE,BATS,EDGEA,EDGX,IEX";
    for (size_t start = 0; start < venues.size();) {
        auto end = venues.find(',', start);
        add(venues.substr(start, end - start));
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    add(current);
    list.push_back("SMART");
    return list;
}
