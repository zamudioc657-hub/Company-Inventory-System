#pragma once

#include <string>

struct Supplier
{
    int id{};
    std::string name;
    std::string contactName;
    std::string email;
    std::string phone;
    std::string address;
    bool active{true};
};
