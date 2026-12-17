#pragma once

#include <string>

struct Category
{
    int id{};
    std::string name;
    std::string description;
    bool active{true};
    int productCount{};
};
