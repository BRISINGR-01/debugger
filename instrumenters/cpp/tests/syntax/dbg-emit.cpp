#include "fstream"
#include "iostream"
#include "string"

void __dbg_emit(const std::string data)
{
    std::ofstream out;
    out.open("/home/alex/Desktop/VSC/debugger/instrumenters/cpp/tests/syntax/.debug/.dbg-socket", std::ios::app);

    std::cout << data << "\n";
    out << data << "\n";
    out.close();
}