#include "os.hpp"
#include <iostream>

int main(){
    std::cout << "Start" << std::endl;
        os::Ofstream file(L"file.bin", os::OpenMode::binary | os::OpenMode::append | os::OpenMode::read_write);
        std::cout << "WRITING 1" << std::endl;
        file.write("Hello Word, how are you doing?", 31);
        std::cout << "FIRST SEEK" << std::endl;
        file.seek((os::Cursor)100);
        file.write("Hello Word, how are you doing?", 31);
        std::cout << "ASKING FOR A CURSOR" << std::endl;
        auto p = file.tell();
        std::cout << "CHANGING IT AGAIN" << std::endl;
        file.seek((os::Cursor)50);
        file.write("Shelton", 8);
        file.seek(p);
        std::cout << "Testing here" << std::endl;

    return 0;
}