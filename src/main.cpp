#include "os.hpp"

int main(){
    {   
        os::Ofstream file("file.bin");
        file.write("Hello Word, how are you doing?", 31);
        file.seek((os::Cursor)100);
        file.write("Hello Word, how are you doing?", 31);
        auto p = file.tell();
        file.seek((os::Cursor)50);
        file.write("Shelton", 8);
        file.seek(p);
    }

    return 0;
}