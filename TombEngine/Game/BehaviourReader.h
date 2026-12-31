#pragma once

#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>

class BehaviourReader
{
    const char* _data;
    const char* _end;

    static void Require(bool valid)
    {
        if (!valid)
            throw std::runtime_error("Invalid or incompatible TEN.BehaviourProfiles.v1 section.");
    }

    template<class T> T Read()
    {
        T value;
        Require(_end - _data >= (int)sizeof(value));
        std::memcpy(&value, _data, sizeof(value));
        _data += sizeof(value);
        return value;
    }

    int ReadCount(int limit)
    {
        int count = Read<int>();
        Require(count >= 0 && count <= limit);
        return count;
    }

    template<class Profile> void ReadValues(Profile& profile, int slots)
    {
        int count = ReadCount(4096);
        for (int i = 0; i < count; i++)
        {
            int length = ReadCount(255);
            Require(length > 0 && _end - _data >= length);
            std::string name(_data, length);
            _data += length;
            int type = ReadCount(2);
            float number = Read<float>();
            Require(std::isfinite(number) && name.find('\0') == std::string::npos && !profile.Has(name));
            if (type == 2)
                Require(number >= -1.0f && number < slots && number == std::trunc(number));
            if (type == 1)
            {
                Require(number == 0.0f || number == 1.0f);
                profile.Set(name, number != 0.0f);
            }
            else
            {
                profile.Set(name, number);
            }
        }
    }

public:
    BehaviourReader(const char* data, const char* end) : _data(data), _end(end) {}

    template<class Handler> void Parse(int slots, int items, Handler handle)
    {
        if (_data == _end)
            return;

        Require(Read<int>() == 0x31564842);
        int length = ReadCount(64 * 1024 * 1024);
        Require(length == _end - _data);
        int count = ReadCount(slots * 2 + items);
        std::set<std::pair<int, int>> seen;
        for (int i = 0; i < count; i++)
        {
            int scope = ReadCount(2);
            int index = ReadCount((scope == 2 ? items : slots) - 1);
            int behaviour = ReadCount(slots - 1);
            Require(scope != 1 || behaviour == index);
            Require(seen.emplace(scope, index).second);
            ReadValues(handle(scope, index, behaviour), slots);
        }
        Require(_data == _end);
    }
};
