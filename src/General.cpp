#include "os.hpp"

os::Wchar_t::Wchar_t(std::size_t len){
    data = static_cast<wchar_t*>(::operator new(sizeof(wchar_t)*len));
}

os::Wchar_t::~Wchar_t() noexcept{
    ::operator delete(data);
}

os::Wchar_t::Wchar_t(Wchar_t&& source) noexcept : data(source.data){
    source.data = nullptr;
}

os::Wchar_t& os::Wchar_t::operator=(Wchar_t&& source) noexcept{
    if(this == &source) return *this;
    data = source.data;
    source.data = nullptr;
    return *this;
}

os::Char::Char(std::size_t len){
    data = static_cast<char*>(::operator new(sizeof(char)*len));
}

os::Char::~Char() noexcept{
    ::operator delete(data);
}

os::Char::Char(Char&& source) noexcept : data(source.data){
    source.data = nullptr;
}

os::Char& os::Char::operator=(Char&& source) noexcept{
    if(this == &source) return *this;
    data = source.data;
    source.data = nullptr;
    return *this;
}

os::Wchar_t os::GlobalFunctions::ascii_to_wide(const char* ascii_str){
    if(!ascii_str) return Wchar_t{};
    std::size_t len{};
    while(ascii_str[len] != '\0'){
        if(ascii_str[len] < 32 || ascii_str[len] >= 127) throw os::exceptions::PathInvalid{};
        if(len == PATH_MAX_SIZE) throw os::exceptions::PathTooLong{};
        ++len;
    }
    os::Wchar_t path{len+1};
    for(std::size_t i{}; i<len; ++i) path.data[i] = static_cast<wchar_t>(ascii_str[i]);
    path.data[len] = L'\0';
    return path;
}

os::Char os::GlobalFunctions::wide_to_ascii(const wchar_t* wide_str){
    if(!wide_str) return os::Char{};
    std::size_t len{};
    while(wide_str[len] != L'\0'){
        if(wide_str[len] < 32 || wide_str[len] >= 127) throw os::exceptions::PathInvalid{};
        if(len == PATH_MAX_SIZE) throw os::exceptions::PathTooLong{};
        ++len;
    }
    os::Char path{len+1};
    for(std::size_t i{}; i<len; ++i) path.data[i] = static_cast<char>(wide_str[i]);
    path.data[len] = '\0';
    return path;
}

os::Ofstream::operator bool() const noexcept{
    return this->is_open();
}

os::Ifstream::operator bool() const noexcept{
    return is_open();
}

std::size_t os::Ifstream::read(unsigned char* container, std::size_t bytes) noexcept{
    if(!is_open() || bytes == 0) return 0;
    std::size_t bytes_read{};
    if(static_cast<bool>(GetFlags() & os::OpenMode::binary)){
        while(bytes_read < bytes){
            if(current_cursor == end_cursor) if(!refil()) break;
            container[bytes_read++] = *current_cursor++;
        }
    }else{
        while(bytes_read < bytes){
            if(current_cursor == end_cursor) if(!refil()) break;
            if(*current_cursor == '\r'){
                ++current_cursor;
                if(current_cursor == end_cursor){
                    if(!refil()){
                        container[bytes_read++] = '\r';
                        break;
                    }
                }
                if(*current_cursor == '\n'){
                    container[bytes_read++] = '\n';
                    ++current_cursor;
                }else{
                    container[bytes_read++] = '\r';
                }
                continue;
            }
            container[bytes_read++] = *current_cursor++;
        }
    }
    return bytes_read;
}

unsigned char os::Ifstream::get(){
    if(!is_open()) throw os::exceptions::FileNotOpenError();
    if(static_cast<bool>(GetFlags() & os::OpenMode::binary)){
        if(current_cursor == end_cursor) if(!refil()) return EndOfFileEOF;
        return *current_cursor;
    }
    if(current_cursor == end_cursor) if(!refil()) return EndOfFileEOF;
    unsigned char ch;
    for(std::size_t i{}; i < (end_cursor - current_cursor) && i < MAX_GET_RANGE; ++i){
        ch = *(current_cursor + i);
        if(ch == '\r' || ch == '\t') continue;
        return ch;
    }return EndOfFileEOF;
}

os::Cursor os::Ifstream::tell() const{
    return (offset * static_cast<os::Cursor>(buffer_size)) + static_cast<os::Cursor>(current_cursor - buffer);
}

// Working ↓

namespace {
    class Stack{
        private:
            char digits[MAX_DIGITS+1]{};
            std::uint8_t counter;
        public:
            Stack() : counter(0){}
            explicit operator bool() noexcept;
            bool push(char digit) noexcept;
            char pop() noexcept;
            std::size_t len() const noexcept{
                return counter;
            }
            char* retrieve() noexcept;
    };

    char digitToChar(std::uint8_t num) noexcept{
        switch (num){
            case 0:
                return '0';
            case 1:
                return '1';
            case 2:
                return '2';
            case 3:
                return '3';
            case 4:
                return '4';
            case 5:
                return '5';
            case 6:
                return '6';
            case 7:
                return '7';
            case 8:
                return '8';
            case 9:
                return '9';
            case 10:
                return '-';
            case 11:
                return FRACTIONAL_SIGN;
            default:
                return '-';
        }
    }

    std::size_t power(std::size_t base, std::size_t expo) noexcept{
        std::size_t temp{1};
        while(expo > 0){
            temp*=base;
            --expo;
        }return temp;
    }

    template <typename NUM>
        requires std::is_arithmetic_v<NUM>
    auto absolute_value(NUM num) noexcept{
        if constexpr (std::is_floating_point_v<NUM>) return (num < 0) ? -static_cast<double>(num) : static_cast<double>(num);
        else return (num < 0) ? -static_cast<std::size_t>(num) : static_cast<std::size_t>(num);
    }

    template <typename T>
        requires std::is_arithmetic_v<T>
    Stack numToChars(T number) noexcept{
        bool flag = (number < 0) ? true : false;
        Stack digits;
        if constexpr(!std::is_floating_point_v<T>){
            number = absolute_value(number);
            do{
                digits.push(digitToChar(number % 10));
                number /= 10;
            }while(number != 0);
            if(flag) digits.push(digitToChar(10));
        } else{
            std::size_t integer_part{static_cast<std::size_t>(absolute_value(number))};
            std::size_t fractional_part{std::size_t((absolute_value(number) - integer_part)*power(10, FRACTIONAL_MAX))};
            std::size_t count{};
            do{
                digits.push(digitToChar(fractional_part % 10));
                fractional_part /= 10;
                ++count;
            }while(fractional_part != 0 && count < FRACTIONAL_MAX);
            digits.push(digitToChar(11));
            do{
                digits.push(digitToChar(integer_part % 10));
                integer_part /= 10;
            }while(integer_part != 0);
            if(flag) digits.push(digitToChar(10));
        }
        return digits;
    }

    bool Stack::push(char digit) noexcept{
        if (counter < MAX_DIGITS){
            digits[counter++] = digit;
            return true;
        }return false;
    }

    char Stack::pop() noexcept{
        if(counter == 0) return '\0';
        return digits[--counter];
    }

    Stack::operator bool() noexcept{
        return counter != 0;
    }

    char* Stack::retrieve() noexcept{
        std::uint8_t target;
        for(std::uint8_t i{}; i<counter; ++i){
            target = counter-1-i;
            if(i >= target) break;
            std::swap(digits[i], digits[target]);
        }return digits;
    }
}

// Working ↑

#define IFSTREAM_OPERATO_OVERLOAD(type)                                                 \
    os::Ifstream& os::Ifstream::operator>>(type& container){                            \
        if(static_cast<bool>(GetFlags() & os::OpenMode::binary)){                       \
            (void)read(reinterpret_cast<unsigned char*>(&container), sizeof(type));     \
        }else{                                                                          \
            unsigned char temp{};                                                       \
            for(std::uint8_t i{}; i<MAX_GET_RANGE; ++i){                                                                \
                temp = get();                                                           \
                if(temp == ' ' || (temp >= '\t' && temp <= '\r')){                      \
                    if(read(&temp, 1) == 0) return *this;                               \
                }else{                                                                  \
                    break;                                                              \
                }                                                                       \
            }                                                                           \
            bool is_negative{false};                                                    \
            if constexpr(std::is_signed_v<type>){                                       \
                if(temp == '-'){                                                        \
                    is_negative = true;                                                 \
                    (void)read(&temp, 1);                                                     \
                    temp = get();                                                       \
                }else if(temp == '+'){                                                  \
                    (void)read(&temp, 1);                                                     \
                    temp = get();                                                       \
                }                                                                       \
            }else if(temp == '+'){                                                      \
                (void)read(&temp, 1);                                                         \
                temp = get();                                                           \
            }                                                                           \
            Stack int_stack;                                                            \
            while(temp >= '0' && temp <= '9'){                                          \
                if(!int_stack.push(static_cast<char>(temp))) break;                     \
                (void)read(&temp, 1);                                                         \
                temp = get();                                                           \
            }                                                                           \
            std::size_t integer_part{};                                                 \
            std::size_t multiplier{1};                                                  \
            while(int_stack){                                                           \
                integer_part += (static_cast<unsigned char>(int_stack.pop()) - '0') * multiplier; \
                multiplier *= 10;                                                       \
            }                                                                           \
            double fractional_part{0.0};                                                \
            if constexpr(std::is_floating_point_v<type>){                               \
                if(temp == FRACTIONAL_SIGN){                                                        \
                    (void)read(&temp, 1);                                                     \
                    temp = get();                                                       \
                    Stack frac_stack;                                                   \
                    while(temp >= '0' && temp <= '9'){                                  \
                        if(!frac_stack.push(static_cast<char>(temp))) break;            \
                        (void)read(&temp, 1);                                                 \
                        temp = get();                                                   \
                    }                                                                   \
                    while(frac_stack){                                                  \
                        fractional_part = (fractional_part + (static_cast<unsigned char>(frac_stack.pop()) - '0')) / 10.0; \
                    }                                                                   \
                }                                                                       \
            }                                                                           \
            if constexpr(std::is_floating_point_v<type>){                               \
                double result{static_cast<double>(integer_part) + fractional_part};     \
                container = static_cast<type>(is_negative ? -result : result);          \
            }else if constexpr(std::is_signed_v<type>){                                 \
                container = is_negative ? -static_cast<type>(integer_part)              \
                                        : static_cast<type>(integer_part);              \
            }else{                                                                      \
                container = static_cast<type>(integer_part);                            \
            }                                                                           \
        }                                                                               \
        return *this;                                                                   \
    }

#define IFSTREAM_OPERATO_OVERLOAD_TXT(type)                                     \
    os::Ifstream& os::Ifstream::operator>>(type& container){                \
        (void)read(reinterpret_cast<unsigned char*>(&container), sizeof(type));   \
        return *this;                                                       \
    }

IFSTREAM_OPERATO_OVERLOAD_TXT(unsigned char)
IFSTREAM_OPERATO_OVERLOAD_TXT(char)
IFSTREAM_OPERATO_OVERLOAD(long double)
IFSTREAM_OPERATO_OVERLOAD(double)
IFSTREAM_OPERATO_OVERLOAD(short)
IFSTREAM_OPERATO_OVERLOAD(float)
IFSTREAM_OPERATO_OVERLOAD(long)
IFSTREAM_OPERATO_OVERLOAD(int)
IFSTREAM_OPERATO_OVERLOAD(unsigned int)
IFSTREAM_OPERATO_OVERLOAD(unsigned long)
IFSTREAM_OPERATO_OVERLOAD(unsigned short)
IFSTREAM_OPERATO_OVERLOAD(unsigned long long)

#undef IFSTREAM_OPERATO_OVERLOAD

os::Ofstream& os::Ofstream::write(const unsigned char* container, std::size_t bytes){
    if(!this->is_open()) return *this;

    auto write_byte = [&](unsigned char C){
            if(current_cursor == end_cursor) flush();
            *(current_cursor++) = C;
        };

    if (static_cast<bool>(GetFlags() & os::OpenMode::binary)){
        for(std::size_t i{}; i < bytes; ++i) write_byte(container[i]);
    }else{
        std::size_t i{};
        while(i < bytes){
            switch (container[i]) {
                case '\n':
                    #if !defined(__linux__)
                        write_byte('\r');
                    #endif
                    write_byte('\n');
                    ++i;
                    break;
                case '\r':
                    if (i + 1 < bytes && container[i + 1] == '\n') {
                        write_byte('\r');
                        write_byte('\n');
                        i+=2;
                    } else{
                        write_byte('\r');
                    }
                    break;
                default:
                    write_byte(container[i++]);
                    break;
            }
        }
        write_byte(DELIMITER_CHAR);
    }
    return *this;
}

os::Ofstream& os::Ofstream::write(const char* container, std::size_t bytes){
    return write(reinterpret_cast<const unsigned char*>(container), bytes);
}

os::Cursor os::Ofstream::tell() const{
    return (offset * static_cast<os::Cursor>(buffer_size)) + static_cast<os::Cursor>(current_cursor - buffer);
}

os::Ofstream& os::Ofstream::operator<<(const unsigned char* buffer){
    std::size_t len{};
    while(buffer[len] != '\0' && len <= WRITE_MAX_SIZE) ++len;
    return this->write(buffer, len);    
}

os::Ofstream& os::Ofstream::operator<<(const char* buffer){
    std::size_t len{};
    while(buffer[len] != '\0' && len <= WRITE_MAX_SIZE) ++len;
    return this->write(reinterpret_cast<const unsigned char*>(buffer), len);
}

#define OPERATOR_OVERLOAD_FUNC_DEFINITIONS(type)                                                                                               \
    os::Ofstream& os::Ofstream::operator<<(type number){                                                                                        \
        if (static_cast<bool>(GetFlags() & os::OpenMode::binary)) return this->write(reinterpret_cast<unsigned char*>(&number), sizeof(number)); \
        Stack buffer{numToChars(number)};                                                                                                         \
        return this->write(buffer.retrieve(), buffer.len());                                                                                       \
    }

OPERATOR_OVERLOAD_FUNC_DEFINITIONS(long double)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(long long)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(double)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(short)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(float)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(long)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(int)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(unsigned int)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(unsigned long)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(unsigned short)
OPERATOR_OVERLOAD_FUNC_DEFINITIONS(unsigned long long)

#undef OPERATOR_OVERLOAD_FUNC_DEFINITIONS

// Working on Version 2

os::PRIVATE_DETAILS::ListDirs::ListDirs() : content(nullptr), content_size(nullptr), len(0){}

os::PRIVATE_DETAILS::ListDirs::ListDirs(ListDirs&& source) noexcept : content_size(source.content_size), content(source.content), len(source.len){
    source.content = nullptr;
    source.content_size = nullptr;
    source.len = 0;
}

os::PRIVATE_DETAILS::ListDirs::~ListDirs() noexcept{
    while(len > 0) ::operator delete(content[--len]);
    ::operator delete(content);
    ::operator delete(content_size);
}

bool os::f_copy(const os::PRIVATE_DETAILS::native_char* original, const os::PRIVATE_DETAILS::native_char* path){
    os::Ifstream copy_from{original, os::OpenMode::binary | os::OpenMode::read | os::OpenMode::share_read};
    os::Ofstream copy_to{path, os::OpenMode::binary | os::OpenMode::write | os::OpenMode::new_file | os::OpenMode::share_none};
    if(!copy_from || !copy_to) return false;

    unsigned char cb[COPY_BUFFER_SIZE] = {};
    auto func = [&](std::size_t range){
        try{
            copy_to.write(cb, range);
        }catch(...){
            throw ;
        }
    };
    std::size_t read;
    while ((read = copy_from.read(cb, COPY_BUFFER_SIZE)) == COPY_BUFFER_SIZE) func(read);
    func(read);
    return true;
}