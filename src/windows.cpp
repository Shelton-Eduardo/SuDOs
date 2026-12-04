#if defined(_WIN32) || defined(_WIN64)

#include "os.hpp"
#ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <Windows.h>

struct os::PRIVATE_DETAILS::StreamBuffer::native_handle{
    HANDLE file_handle;
    os::OpenMode flags;

    native_handle();
    native_handle(const native_char* file, os::OpenMode method, StreamBuffer& owner);
    ~native_handle() noexcept;

    // essential functions
    void open(const native_char* file, os::OpenMode mode, StreamBuffer& owner);
    void close() noexcept;
};

os::PRIVATE_DETAILS::StreamBuffer::StreamBuffer() : File_Handle(nullptr){
    buffer = static_cast<unsigned char*>(VirtualAlloc(
        NULL,
        buffer_size,
        MEM_COMMIT | MEM_RESERVE,
        PAGE_READWRITE
    ));
    if(!buffer) throw os::exceptions::BufferFailure{};
    end_cursor = current_cursor = buffer;
    offset = os::Cursor::npos;
    File_Handle = new native_handle();
}

os::PRIVATE_DETAILS::StreamBuffer::~StreamBuffer(){
    if(buffer){
        VirtualFree(buffer, 0, MEM_RELEASE);
        current_cursor = end_cursor = buffer = nullptr;
    } delete File_Handle;
}

os::PRIVATE_DETAILS::StreamBuffer::native_handle::native_handle() : file_handle(INVALID_HANDLE_VALUE), flags(os::OpenMode::NONE){}

os::PRIVATE_DETAILS::StreamBuffer::native_handle::native_handle(const native_char* file, os::OpenMode method, StreamBuffer& owner) : file_handle(INVALID_HANDLE_VALUE){
    this->open(file, method, owner);
}

os::PRIVATE_DETAILS::StreamBuffer::native_handle::~native_handle() noexcept{
    this->close();
}

os::OpenMode os::PRIVATE_DETAILS::StreamBuffer::GetFlags() const noexcept{
    return File_Handle->flags;
}

void os::PRIVATE_DETAILS::StreamBuffer::native_handle::open(const native_char* file, os::OpenMode mode, StreamBuffer& owner){
    if(file_handle != INVALID_HANDLE_VALUE) return ;
         file_handle = CreateFileW(
            file,
            ((mode & os::OpenMode::read_write) == os::OpenMode::read_write || static_cast<bool>(mode & os::OpenMode::append))
                ? (GENERIC_READ | GENERIC_WRITE) :
            static_cast<bool>(mode & os::OpenMode::read)
                ? GENERIC_READ :
            static_cast<bool>(mode & os::OpenMode::write)
                ? GENERIC_WRITE : 0,
            static_cast<DWORD>((mode >> 4) & static_cast<os::OpenMode>(0b0111)) | FILE_SHARE_READ,
            NULL,
            static_cast<bool>(mode & os::OpenMode::new_file) ? CREATE_ALWAYS :
            static_cast<bool>(mode & (os::OpenMode::write | os::OpenMode::append)) ? OPEN_ALWAYS : OPEN_EXISTING,
            static_cast<bool>(mode & (os::OpenMode::write | os::OpenMode::append))
                ? (FILE_ATTRIBUTE_NORMAL | FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH)
                : (FILE_ATTRIBUTE_NORMAL | FILE_FLAG_NO_BUFFERING),
            NULL
        );
    if(file_handle == INVALID_HANDLE_VALUE){
        switch (GetLastError()) {
            case ERROR_FILE_NOT_FOUND:
                throw os::exceptions::FileNotFound();
            case ERROR_PATH_NOT_FOUND:
                throw os::exceptions::PathNotFound();
            case ERROR_SHARING_VIOLATION:
            case ERROR_ACCESS_DENIED:
                throw os::exceptions::FileAccessDenied();
            case ERROR_FILE_EXISTS:
            case ERROR_ALREADY_EXISTS:
                throw os::exceptions::FileAlreadyExists();
            default:
                throw os::exceptions::FileUnknownError();
        }
    }
    
    if( static_cast<bool>(mode & os::OpenMode::write) && static_cast<bool>(mode & os::OpenMode::append)){
        LARGE_INTEGER file_size{};
        LARGE_INTEGER setoffset{};
        if(!GetFileSizeEx(file_handle, &file_size)) throw os::exceptions::FileReadError();
        setoffset.QuadPart = file_size.QuadPart - (file_size.QuadPart % buffer_size);
        if(!SetFilePointerEx(file_handle, setoffset, NULL, FILE_BEGIN)) throw os::exceptions::FileSeekError();
        if((file_size.QuadPart % buffer_size) > 0) (void)owner.refil(false);
        owner.offset = static_cast<os::Cursor>(file_size.QuadPart / buffer_size);
        owner.current_cursor = owner.buffer + (file_size.QuadPart % buffer_size);
        owner.end_cursor = owner.buffer + buffer_size;
        if(!SetFilePointerEx(file_handle, setoffset, NULL, FILE_BEGIN)) throw os::exceptions::FileSeekError();
    }

    flags = mode;
}

void os::PRIVATE_DETAILS::StreamBuffer::native_handle::close() noexcept{
    if(file_handle != INVALID_HANDLE_VALUE) CloseHandle(file_handle);
    file_handle = INVALID_HANDLE_VALUE;
    flags = os::OpenMode(0b0000'0000);
}

bool os::PRIVATE_DETAILS::StreamBuffer::is_open() const noexcept{
    return File_Handle->file_handle != INVALID_HANDLE_VALUE;
}

bool os::PRIVATE_DETAILS::StreamBuffer::refil(bool update) noexcept{
    if(File_Handle->file_handle == INVALID_HANDLE_VALUE){
        current_cursor = end_cursor = buffer;
        return false;
    }
    DWORD read{};
    BOOL stat = ReadFile(
        File_Handle->file_handle,
        buffer,
        buffer_size,
        &read,
        NULL
    );

    if(!stat){
        current_cursor = end_cursor = buffer;
        DWORD err = stat ? 0 : GetLastError(); // Debugging Purposes, to remove later on
        return false;
    }else if(read == 0){
        current_cursor = end_cursor = buffer;
        return false;
    }
    if(update) offset = offset + static_cast<os::Cursor>(1);
    current_cursor = buffer;
    end_cursor = buffer + read;
    return true;
}

os::Ifstream::Ifstream() : StreamBuffer(){}

os::Ifstream::Ifstream(const os::PRIVATE_DETAILS::native_char* file, os::OpenMode mode) : StreamBuffer(){
    this->open(file, mode);
}

void os::Ifstream::open(const os::PRIVATE_DETAILS::native_char* file, os::OpenMode flags){
    if(File_Handle->file_handle != INVALID_HANDLE_VALUE) return;
    flags = (flags & ~(os::OpenMode::write | os::OpenMode::append | os::OpenMode::new_file)) | os::OpenMode::read;
    File_Handle->open(file, flags, *this);
}

void os::Ifstream::close(){
    File_Handle->close();
    current_cursor = end_cursor = buffer;
    offset = os::Cursor::npos;
}

void os::Ifstream::seek(os::Cursor position){
    LARGE_INTEGER aligned_pos{};
        aligned_pos.QuadPart = static_cast<LONGLONG>(
            (position / static_cast<os::Cursor>(buffer_size)) * static_cast<os::Cursor>(buffer_size));
    SetFilePointerEx(
        File_Handle->file_handle,
        aligned_pos,
        NULL,
        FILE_BEGIN
        );
    if(!refil(false)) throw os::exceptions::FileSeekError{};
    if((buffer + (static_cast<std::size_t>(position) % buffer_size)) >= end_cursor) throw os::exceptions::FileSeekError{};
    current_cursor = buffer + (static_cast<std::size_t>(position) % buffer_size);
    offset = position / static_cast<os::Cursor>(buffer_size);
}

os::Ofstream::Ofstream() : StreamBuffer(){}

os::Ofstream::Ofstream(const os::PRIVATE_DETAILS::native_char* path, os::OpenMode mode) : StreamBuffer(){
    this->open(path, mode);
}

void os::Ofstream::open(const os::PRIVATE_DETAILS::native_char* path, os::OpenMode flags){
    if(File_Handle->file_handle != INVALID_HANDLE_VALUE) return;
    flags = flags | os::OpenMode::write | os::OpenMode::read;
    File_Handle->open(path, flags, *this);
    if(offset == os::Cursor::npos){
        offset = os::Cursor::start;
        end_cursor = buffer + buffer_size;
    }
}

os::Ofstream::~Ofstream() noexcept{
    this->close();
}

void os::Ofstream::seekp(os::Cursor pos_off) noexcept{
    LARGE_INTEGER aligned_pos{};
        aligned_pos.QuadPart = static_cast<LONGLONG>(
            (pos_off * static_cast<os::Cursor>(buffer_size))
        );
    SetFilePointerEx(
        File_Handle->file_handle,
        aligned_pos,
        NULL,
        FILE_BEGIN
    );
}

void os::Ofstream::flush(){
    if(File_Handle->file_handle == INVALID_HANDLE_VALUE) return ;
    this->seekp(offset); // just in case the filepointer is not at current offset
    DWORD written{};
    // while(current_cursor < end_cursor) *(current_cursor++) = '\0'; // overiding the leftover bytes
    BOOL state = WriteFile(
        File_Handle->file_handle,
        buffer,
        buffer_size,
        &written,
        NULL
    );
    if(!state || written == 0) return ;
    offset = offset + static_cast<os::Cursor>(1ULL);
    current_cursor = buffer;
    end_cursor = buffer + buffer_size;
}

void os::Ofstream::seek(os::Cursor position){
    if(!is_open()) throw os::exceptions::FileNotOpenError();
    if(!static_cast<bool>(GetFlags() & os::OpenMode::read)) throw os::exceptions::FileSeekError{"FILE NOT OPEN FOR SEEKING OPERATIONS, PLEASE OPEN IT ALONGSIDE READ MODE FLAG"};
    flush();
    LARGE_INTEGER aligned_pos{};
        aligned_pos.QuadPart = static_cast<LONGLONG>(
            (position / static_cast<os::Cursor>(buffer_size)) * static_cast<os::Cursor>(buffer_size)
        );
    BOOL state = SetFilePointerEx(
        File_Handle->file_handle,
        aligned_pos,
        NULL,
        FILE_BEGIN
    );
    if(!refil(false)) throw os::exceptions::FileSeekError{};
    current_cursor = buffer + (static_cast<std::size_t>(position) % (buffer_size));
    offset = position / static_cast<os::Cursor>(buffer_size);
    end_cursor = buffer + buffer_size;
}

void os::Ofstream::close(){
    if(File_Handle->file_handle == INVALID_HANDLE_VALUE) return ;
    std::size_t total_size = (static_cast<std::size_t>(offset) * buffer_size) + (current_cursor - buffer);
    flush();
    FILE_END_OF_FILE_INFO wflag{};
    wflag.EndOfFile.QuadPart = static_cast<LONGLONG>(total_size);
    SetFileInformationByHandle(File_Handle->file_handle, FileEndOfFileInfo, &wflag, sizeof(wflag));
    CloseHandle(File_Handle->file_handle);
    File_Handle->file_handle = INVALID_HANDLE_VALUE;
    current_cursor = end_cursor = buffer;
    offset = os::Cursor::npos;
    File_Handle->close();
}

void os::PRIVATE_DETAILS::ListDirs::refil(){
    wchar_t** tempA = static_cast<wchar_t**>(::operator new(sizeof(wchar_t*) * ((len!=0) ? len * 2 : 10)));
    std::size_t* tempB = static_cast<std::size_t*>(::operator new(sizeof(std::size_t) * ((len != 0) ? len * 2 : 10)));
    for(std::size_t i{}; i<len; ++i){
        ::new(&tempA[i]) wchar_t*(content[i]);
        ::new(&tempB[i]) std::size_t(content_size[i]);
    }
    ::operator delete(content);
    ::operator delete(content_size);
    content = tempA;
    content_size = tempB;
}

void os::PRIVATE_DETAILS::ListDirs::add(const wchar_t* data, std::size_t size){
    if(!data) return ;
    if(len % 10 == 0) refil();
    std::size_t length{};
    while(data[length] != L'\0') ++length;
    wchar_t* entry = static_cast<wchar_t*>(::operator new(sizeof(wchar_t) * (length + 1)));
    for(std::size_t i{}; i<length; ++i) ::new(&entry[i]) wchar_t(data[i]);
    entry[length] = L'\0';
    ::new(&content[len]) wchar_t*(entry);
    ::new(&content_size[len]) std::size_t(size);
    ++len;
}

namespace os::PRIVATE_DETAILS {
    std::ostream& operator<<(std::ostream& printer_txt, const ListDirs& source) {
        for(std::size_t i{}; i<source.len; ++i) printer_txt << os::GlobalFunctions::wide_to_ascii((source.content[i])).data <<
                    "--------------------" << source.content_size[i] << '\n';
        return printer_txt;
    }
}

os::PRIVATE_DETAILS::ListDirs os::listdir(const wchar_t* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    WIN32_FIND_DATAW data;
    HANDLE files = FindFirstFileExW(
        path,
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        NULL,
        FIND_FIRST_EX_LARGE_FETCH
    );
    if(files == INVALID_HANDLE_VALUE) return temp;
    do{
        temp.add(data.cFileName, (static_cast<std::size_t>(data.nFileSizeHigh) << 32 | static_cast<std::size_t>(data.nFileSizeLow)));
    }while(FindNextFileW(files, &data) != 0);
    FindClose(files);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirF(const wchar_t* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    WIN32_FIND_DATAW data;
    HANDLE files = FindFirstFileExW(
        path,
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        NULL,
        FIND_FIRST_EX_LARGE_FETCH
    );
    if(files == INVALID_HANDLE_VALUE) return temp;
    do{
        if((data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) == 0 &&
         !((data.cFileName[0] == L'.' && data.cFileName[1] == L'\0') ||
          (data.cFileName[0] == L'.' && data.cFileName[1] == L'.' && data.cFileName[2] == L'\0'))) temp.add(data.cFileName, (static_cast<std::size_t>(data.nFileSizeHigh) << 32 | static_cast<std::size_t>(data.nFileSizeLow)));
    }while(FindNextFileW(files, &data) != 0);
    FindClose(files);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirD(const wchar_t* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    WIN32_FIND_DATAW data;
    HANDLE files = FindFirstFileExW(
        path,
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        NULL,
        FIND_FIRST_EX_LARGE_FETCH
    );
    if(files == INVALID_HANDLE_VALUE) return temp;
    do{
        if((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !((data.cFileName[0] == L'.' && data.cFileName[1] == L'\0') || (data.cFileName[0] == L'.' && data.cFileName[1] == L'.' && data.cFileName[2] == L'\0'))) temp.add(data.cFileName, (static_cast<std::size_t>(data.nFileSizeHigh) << 32 | static_cast<std::size_t>(data.nFileSizeLow)));
    }while(FindNextFileW(files, &data) != 0);
    FindClose(files);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirH(const wchar_t* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    WIN32_FIND_DATAW data;
    HANDLE files = FindFirstFileExW(
        path,
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        NULL,
        FIND_FIRST_EX_LARGE_FETCH
    );
    if(files == INVALID_HANDLE_VALUE) return temp;
    do{
        if((data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) &&
         !((data.cFileName[0] == L'.' && data.cFileName[1] == L'\0') ||
          (data.cFileName[0] == L'.' && data.cFileName[1] == L'.' && data.cFileName[2] == L'\0'))) temp.add(data.cFileName, (static_cast<std::size_t>(data.nFileSizeHigh) << 32 | static_cast<std::size_t>(data.nFileSizeLow)));
    }while(FindNextFileW(files, &data) != 0);
    FindClose(files);
    return temp;
}

os::PRIVATE_DETAILS::NativeChar os::getcwd() {
    DWORD buffer_size = GetCurrentDirectoryW(0, nullptr);
    if (buffer_size == 0) throw os::exceptions::SystemFailureError{};
    os::Wchar_t buffer{buffer_size + 1};
    DWORD written = GetCurrentDirectoryW(buffer_size, buffer.data);
    if (written == 0 || written >= buffer_size) throw os::exceptions::SystemFailureError{};
    buffer.data[buffer_size -1] = L'\\';
    buffer.data[buffer_size] = L'\0';
    return buffer;
}

bool os::chwdir(const os::PRIVATE_DETAILS::native_char* path) noexcept{
    return SetCurrentDirectoryW(path);
}

bool os::fd_rename(const os::PRIVATE_DETAILS::native_char* old_name, const os::PRIVATE_DETAILS::native_char* new_name){
    return static_cast<bool>(::MoveFileExW(
        old_name,
        new_name,
        MOVEFILE_WRITE_THROUGH
    ));
}

bool os::d_create(const os::PRIVATE_DETAILS::native_char* path){
    if(!path) return false;
    return (CreateDirectoryW(
        path,
        NULL
    )) ? true : false;
}

bool os::f_remove(const os::PRIVATE_DETAILS::native_char* file){
    if (!file) return false;
    return ((DeleteFileW(
        file
    ) == 0) ? false : true);
}

bool os::d_remove(const os::PRIVATE_DETAILS::native_char* path){
    if (!path) return false;
    return ((RemoveDirectoryW(
        path
    ) == 0) ? false : true);
}

#endif