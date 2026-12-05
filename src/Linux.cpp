#if defined(__linux__)

#include "os.hpp"
#ifndef _GNU_SOURCE
    #define _GNU_SOURCE
#endif
#define _FILE_OFFSET_BITS 64
#include <sys/mman.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>

#define INVALID_HANDLE_VALUE -1

struct os::PRIVATE_DETAILS::StreamBuffer::native_handle{
    int file_handle;
    os::OpenMode flags;
    char padding[3];

    native_handle();
    native_handle(const native_char* file, os::OpenMode method, StreamBuffer& owner);
    ~native_handle() noexcept;

    // essential functions
    void open(const native_char* file, os::OpenMode mode, StreamBuffer& owner);
    void close() noexcept;
};

os::PRIVATE_DETAILS::StreamBuffer::StreamBuffer() : File_Handle(nullptr){
    buffer = static_cast<unsigned char*>(::mmap(
        nullptr,
        buffer_size,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0
    ));
    if(!buffer) throw os::exceptions::BufferFailure{};
    end_cursor = current_cursor = buffer;
    offset = os::Cursor::npos;
    File_Handle = new native_handle();
}

os::PRIVATE_DETAILS::StreamBuffer::~StreamBuffer(){
    if(buffer){
        ::munmap(buffer, buffer_size);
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
    file_handle = ::open(
        file,
        // Read_Write Conditions
        ((mode & os::OpenMode::read_write) == os::OpenMode::read_write) ?
            (static_cast<bool>(mode & os::OpenMode::new_file)) ? // Cond True (read_write + new_file)
                (static_cast<bool>(mode & os::OpenMode::append)) ?
                    O_RDWR | O_DIRECT | O_DSYNC | O_CREAT : O_RDWR | O_DIRECT | O_DSYNC | O_CREAT | O_TRUNC
                : // Cond False (read_write + existing file)
                (static_cast<bool>(mode & os::OpenMode::append)) ?
                    O_RDWR | O_DIRECT | O_DSYNC : O_RDWR | O_DIRECT | O_DSYNC | O_TRUNC
        :
        // Cond False (ReadWrite) -> Write Only Conditions
        (static_cast<bool>(mode & os::OpenMode::write)) ?
            (static_cast<bool>(mode & os::OpenMode::new_file)) ? // Cond True (write + new_file)
                (static_cast<bool>(mode & os::OpenMode::append)) ?
                    O_RDWR | O_DIRECT | O_DSYNC | O_CREAT : O_WRONLY | O_DIRECT | O_DSYNC | O_CREAT | O_TRUNC
                : // Cond False (write + existing file)
                (static_cast<bool>(mode & os::OpenMode::append)) ?
                    O_RDWR | O_DIRECT | O_DSYNC : O_WRONLY | O_DIRECT | O_DSYNC | O_TRUNC
        :
        // Cond False (Write) -> Read Only by default
        (static_cast<bool>(mode & os::OpenMode::new_file)) ?
            O_RDONLY | O_DIRECT | O_CREAT : O_RDONLY | O_DIRECT
        ,
        0666
    );
    if (file_handle == INVALID_HANDLE_VALUE){
        switch (errno) {
            case ENOENT:
                throw os::exceptions::FileNotFound();
            case ENOTDIR:
                throw os::exceptions::PathNotFound();
            case EACCES:
            case EPERM:
            case EROFS:
            case ETXTBSY:
            case EBUSY: // Equivalent to ERROR_SHARING_VIOLATION if flock/FUSE denies access
                throw os::exceptions::FileAccessDenied();
            case EEXIST:
                throw os::exceptions::FileAlreadyExists();
            case ENAMETOOLONG:
                throw os::exceptions::PathTooLong();
            case EISDIR:
            case ELOOP:
            case EFAULT:
                throw os::exceptions::PathInvalid();
            default:
                throw os::exceptions::FileUnknownError();
        }
    }

    if (static_cast<bool>(mode & os::OpenMode::write) && static_cast<bool>(mode & os::OpenMode::append)) {
        struct stat st {};
        if (::fstat(file_handle, &st) == -1) throw os::exceptions::FileReadError();
        const off_t file_size = st.st_size;
        const off_t setoffset = file_size - (file_size % buffer_size);
        owner.offset = static_cast<os::Cursor>(file_size / buffer_size);
        if (::lseek(file_handle, setoffset, SEEK_SET) == -1) throw os::exceptions::FileSeekError();
        if ((file_size % buffer_size) > 0) (void)owner.refil(false);

        owner.current_cursor = owner.buffer + (file_size % buffer_size);
        owner.end_cursor = owner.buffer + buffer_size;

        if (::lseek(file_handle, setoffset, SEEK_SET) == -1) throw os::exceptions::FileSeekError();
    }
    flags = mode;
}

void os::PRIVATE_DETAILS::StreamBuffer::native_handle::close() noexcept{
    if(file_handle != INVALID_HANDLE_VALUE) ::close(file_handle);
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
    ssize_t read = ::read(
        File_Handle->file_handle,
        buffer,
        buffer_size
    );
    if(read == -1){ // the function is no except, so we cant throw but during debugging we need to know whats going
        current_cursor = end_cursor = buffer;
        switch (errno){
            case EAGAIN:
                return false;
            case EBADF:
                return false;
            case EINTR:
                return false;
            case EFAULT:
                return false;
            case EINVAL:
            case EIO:
                return false;
            default:
                return false;
        }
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
    off_t aligned_pos = 
        static_cast<std::size_t>(position / static_cast<os::Cursor>(buffer_size) * static_cast<os::Cursor>(buffer_size));
    off_t state = lseek( // debugging purposes, remove the var in the end
        File_Handle->file_handle,
        aligned_pos,
        SEEK_SET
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
     off_t aligned_pos = 
        static_cast<std::size_t>(pos_off * static_cast<os::Cursor>(buffer_size));
    lseek(
        File_Handle->file_handle,
        aligned_pos,
        SEEK_SET
    );
}

void os::Ofstream::flush(){
    if(File_Handle->file_handle == INVALID_HANDLE_VALUE) return ;
    this->seekp(offset);
    ssize_t written = ::write(
        File_Handle->file_handle,
        buffer,
        buffer_size
    );
    if(written <= 0) return ;
    offset = offset + static_cast<os::Cursor>(1ULL);
    current_cursor = buffer;
    end_cursor = buffer + buffer_size;
}

void os::Ofstream::seek(os::Cursor position){
    if(!is_open()) throw os::exceptions::FileNotOpenError();
    if(!static_cast<bool>(GetFlags() & os::OpenMode::read)) throw os::exceptions::FileSeekError{"FILE NOT OPEN FOR SEEKING OPERATIONS, PLEASE OPEN IT ALONGSIDE READ MODE FLAG"};
    flush();
    off_t aligned_pos = 
        static_cast<std::size_t>(position / static_cast<os::Cursor>(buffer_size) * static_cast<os::Cursor>(buffer_size));
    off_t state = ::lseek( // debugging purposes, remove the var in the end
        File_Handle->file_handle,
        aligned_pos,
        SEEK_SET
    );
    if(!refil(false)) throw os::exceptions::FileSeekError{};
    if((buffer + (static_cast<std::size_t>(position) % buffer_size)) >= end_cursor) throw os::exceptions::FileSeekError{};
    current_cursor = buffer + (static_cast<std::size_t>(position) % buffer_size);
    offset = position / static_cast<os::Cursor>(buffer_size);
}

void os::Ofstream::close(){
    if(File_Handle->file_handle == INVALID_HANDLE_VALUE) return ;
    std::size_t total_size = (static_cast<std::size_t>(offset) * buffer_size) + (current_cursor - buffer);
    flush();
    ::ftruncate64(File_Handle->file_handle, total_size);
    ::close(File_Handle->file_handle);
    File_Handle->file_handle = INVALID_HANDLE_VALUE;
    current_cursor = end_cursor = buffer;
    offset = os::Cursor::npos;
    File_Handle->close();
}

void os::PRIVATE_DETAILS::ListDirs::refil(){
    native_char** tempA = static_cast<native_char**>(::operator new(sizeof(native_char*) * ((len!=0) ? len * 2 : 10)));
    std::size_t* tempB = static_cast<std::size_t*>(::operator new(sizeof(std::size_t) * ((len != 0) ? len * 2 : 10)));
    for(std::size_t i{}; i<len; ++i){
        ::new(&tempA[i]) native_char*(content[i]);
        ::new(&tempB[i]) std::size_t(content_size[i]);
    }
    ::operator delete(content);
    ::operator delete(content_size);
    content = tempA;
    content_size = tempB;
}

void os::PRIVATE_DETAILS::ListDirs::add(const native_char* data, std::size_t size){
    if(!data) return ;
    if(len % 10 == 0) refil();
    std::size_t length{};
    while(data[length] != L'\0') ++length;
    native_char* entry = static_cast<native_char*>(::operator new(sizeof(native_char) * (length + 1)));
    for(std::size_t i{}; i<length; ++i) ::new(&entry[i]) native_char(data[i]);
    entry[length] = L'\0';
    ::new(&content[len]) native_char*(entry);
    ::new(&content_size[len]) std::size_t(size);
    ++len;
}

namespace os::PRIVATE_DETAILS {
    std::ostream& operator<<(std::ostream& printer_txt, const ListDirs& source) {
        for(std::size_t i{}; i<source.len; ++i) printer_txt << source.content[i] <<
                    "--------------------" << source.content_size[i] << '\n';
        return printer_txt;
    }
}

os::PRIVATE_DETAILS::ListDirs os::listdir(const os::PRIVATE_DETAILS::native_char* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    DIR* dir = opendir(path);
    if(!dir) return temp;
    int fd = dirfd(dir);
    struct dirent* entry;
    struct stat st;
    while((entry = readdir(dir)) != nullptr){
        std::size_t size = (fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && !S_ISDIR(st.st_mode))
            ? static_cast<std::size_t>(st.st_size) : 0;
        temp.add(entry->d_name, size);
    }
    closedir(dir);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirF(const os::PRIVATE_DETAILS::native_char* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    DIR* dir = opendir(path);
    if(!dir) return temp;
    int fd = dirfd(dir);
    struct dirent* entry;
    struct stat st;
    while((entry = readdir(dir)) != nullptr){
        if(entry->d_name[0] != '.' &&
           fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
           !S_ISDIR(st.st_mode)) temp.add(entry->d_name, static_cast<std::size_t>(st.st_size));
    }
    closedir(dir);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirD(const os::PRIVATE_DETAILS::native_char* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    DIR* dir = opendir(path);
    if(!dir) return temp;
    int fd = dirfd(dir);
    struct dirent* entry;
    struct stat st;
    while((entry = readdir(dir)) != nullptr){
        if(!((entry->d_name[0] == '.' && entry->d_name[1] == '\0') ||
             (entry->d_name[0] == '.' && entry->d_name[1] == '.' && entry->d_name[2] == '\0')) &&
           fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
           S_ISDIR(st.st_mode)) temp.add(entry->d_name, 0);
    }
    closedir(dir);
    return temp;
}

os::PRIVATE_DETAILS::ListDirs os::listdirH(const os::PRIVATE_DETAILS::native_char* path){
    os::PRIVATE_DETAILS::ListDirs temp{};
    if(!path) return temp;
    DIR* dir = opendir(path);
    if(!dir) return temp;
    int fd = dirfd(dir);
    struct dirent* entry;
    struct stat st;
    while((entry = readdir(dir)) != nullptr){
        if(entry->d_name[0] == '.' &&
           !((entry->d_name[0] == '.' && entry->d_name[1] == '\0') ||
             (entry->d_name[0] == '.' && entry->d_name[1] == '.' && entry->d_name[2] == '\0'))){
            std::size_t size = (fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && !S_ISDIR(st.st_mode))
                ? static_cast<std::size_t>(st.st_size) : 0;
            temp.add(entry->d_name, size);
        }
    }
    closedir(dir);
    return temp;
}

os::PRIVATE_DETAILS::NativeChar os::getcwd() {
    for(std::size_t i{64}; i <= 4096; i*=2){
        os::Char path{i+1};  // just in case the path is exactly i size
        char* temp = ::getcwd(path.data, i);
        if( temp == nullptr){
            if(errno == ERANGE) continue;
            throw os::exceptions::SystemFailureError{};
        }
        i = 0;
        while(path.data[i] != '\0') ++i;
        if(path.data[i-1] != '/'){
            path.data[i] = '/';
            path.data[i+1] = '\0';
        }
        return path;
    }throw os::exceptions::SystemFailureError{};
}

bool os::chwdir(const os::PRIVATE_DETAILS::native_char* path) noexcept{
    return static_cast<bool>(::chdir(path));
}

bool os::fd_rename(const os::PRIVATE_DETAILS::native_char* old_name, const os::PRIVATE_DETAILS::native_char* new_name){
    return (::rename(old_name, new_name) == 0) ? true : false; 
}

bool os::d_create(const os::PRIVATE_DETAILS::native_char* path){
    if(!path) return false;
    return (::mkdir(
        path,
        0777
    ) == 0) ? true : false;
}

bool os::f_remove(const os::PRIVATE_DETAILS::native_char* file){
    if (!file) return false;
    return (::unlink(file) == 0);
}

bool os::d_remove(const os::PRIVATE_DETAILS::native_char* path){
    if (!path) return false;
    return (::rmdir(path) == 0);
}

#endif