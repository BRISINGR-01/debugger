#include <cstddef>
#include <initializer_list>
#include <iostream>
#include <map>
#include <vector>

// DO NOT FORMAT

int main()
{
    for (size_t i = 1; i < 5; i++)
    {
        i += 1;
        std::cout << i << '\n';
        for (size_t ii = 11; ii < 12; ii++)
        {
            ii += 1;
        }
    }

    for (size_t i = 2; i < 3; i++)
        ;
    for (size_t i = 3, ii = 1; i <= 3 && ii < 6; ii += 2, i++)
        ;

    for (
        size_t i = 4

        ;

        i < 6;

        i++)
    {
        i++;
    }

    // -----------------------------

    int a = 5;
    for (; a < 6; a++)
        ;

    const std::vector<int> nums{3, 4, 5};
    for (auto &&i : nums)
    {
        const auto b = i * 2;
    }

    std::map<int, int> m{{1, 2}, {3, 4}, {5, 6}};
    for (auto &[idx, val] : m)
    {
    }

    for (auto &&i : {3, 4, 5})
        const auto b = i * 2;

    for (auto &&i : {3, 4, 5})
        const auto c = i * (i % 2);

    for (auto &&i : {3, 4, 5})
    {
        const auto c = i * 2;
    }

    return 0;
}