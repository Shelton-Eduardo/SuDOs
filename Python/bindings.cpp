#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <string>
#include "os.hpp"

namespace py = pybind11;
using namespace pybind11::literals;

PYBIND11_MODULE(sudos, m) {
    m.doc() = "SuDOs v3.0.0 — Direct Unbuffered File I/O & Filesystem Utilities";

    // 1. Map C++ exceptions to native Python exceptions
    py::register_exception<os::exceptions::FileNotFound>(m, "FileNotFoundError");
    py::register_exception<os::exceptions::FileAlreadyExists>(m, "FileAlreadyExistsError");
    py::register_exception<os::exceptions::FileAccessDenied>(m, "FileAccessDeniedError");
    py::register_exception<os::exceptions::FileSeekError>(m, "FileSeekError");
    py::register_exception<os::exceptions::FileNotOpenError>(m, "FileNotOpenError");
    py::register_exception<os::exceptions::BufferFailure>(m, "BufferFailureError");
    py::register_exception<os::exceptions::SystemFailureError>(m, "SystemFailureError");

    // 2. OpenMode bitflags (py::arithmetic() enables | and & in Python)
    py::enum_<os::OpenMode>(m, "OpenMode", py::arithmetic())
        .value("read", os::OpenMode::read)
        .value("write", os::OpenMode::write)
        .value("read_write", os::OpenMode::read_write)
        .value("append", os::OpenMode::append)
        .value("binary", os::OpenMode::binary)
        .value("share_none", os::OpenMode::share_none)
        .value("share_read", os::OpenMode::share_read)
        .value("share_write", os::OpenMode::share_write)
        .value("share_read_write", os::OpenMode::share_read_write)
        .value("share_delete", os::OpenMode::share_delete)
        .value("share_all", os::OpenMode::share_all)
        .value("new_file", os::OpenMode::new_file)
        .value("NONE", os::OpenMode::NONE);

    // 3. Unbuffered Ofstream (accepts bytes, bytearray, memoryview, or NumPy array zero-copy)
    py::class_<os::Ofstream>(m, "Ofstream")
        .def(py::init<const os::PRIVATE_DETAILS::native_char*, os::OpenMode>(),
             "path"_a, "mode"_a = os::OpenMode::write | os::OpenMode::binary | os::OpenMode::new_file)
        .def("write", [](os::Ofstream& self, py::buffer data) {
            py::buffer_info info = data.request();
            const auto* ptr = static_cast<const unsigned char*>(info.ptr);
            const auto total_bytes = static_cast<std::size_t>(info.size * info.itemsize);
            py::gil_scoped_release release;
            self.write(ptr, total_bytes);
        })
        .def("seek", [](os::Ofstream& self, std::size_t pos) {
            py::gil_scoped_release release;
            self.seek(static_cast<os::Cursor>(pos));
        })
        .def("tell", [](const os::Ofstream& self) { return static_cast<std::size_t>(self.tell()); })
        .def("is_open", &os::Ofstream::is_open)
        .def("close", &os::Ofstream::close)
        .def("__bool__", &os::Ofstream::operator bool)
        .def("__enter__", [](os::Ofstream& self) -> os::Ofstream& { return self; })
        .def("__exit__", [](os::Ofstream& self, py::args) { self.close(); });

    // 4. Unbuffered Ifstream (writes directly into writable bytearray / memoryview / NumPy array)
    py::class_<os::Ifstream>(m, "Ifstream")
        .def(py::init<const os::PRIVATE_DETAILS::native_char*, os::OpenMode>(),
             "path"_a, "mode"_a = os::OpenMode::read | os::OpenMode::binary)
        .def("read_into", [](os::Ifstream& self, py::buffer out_buf) {
            py::buffer_info info = out_buf.request(true); // true = require writable buffer
            auto* ptr = static_cast<unsigned char*>(info.ptr);
            const auto capacity = static_cast<std::size_t>(info.size * info.itemsize);
            py::gil_scoped_release release;
            return self.read(ptr, capacity);
        })
        .def("seek", [](os::Ifstream& self, std::size_t pos) {
            py::gil_scoped_release release;
            self.seek(static_cast<os::Cursor>(pos));
        })
        .def("tell", [](const os::Ifstream& self) { return static_cast<std::size_t>(self.tell()); })
        .def("is_open", &os::Ifstream::is_open)
        .def("close", &os::Ifstream::close)
        .def("__bool__", &os::Ifstream::operator bool)
        .def("__enter__", [](os::Ifstream& self) -> os::Ifstream& { return self; })
        .def("__exit__", [](os::Ifstream& self, py::args) { self.close(); });

    // 5. v3.0.0 Directory Enumeration & Filesystem Utilities
    auto wrap_listdir = [](auto fn, const os::PRIVATE_DETAILS::native_char* path) {
    auto res = [&]() {
        py::gil_scoped_release release;
        return fn(path);
    }();
    py::list entries;
    for (std::size_t i = 0; i < res.len; ++i) {
        entries.append(py::make_tuple(res.content[i], res.content_size[i]));
    }
    return entries;
};

    m.def("listdir",  [&](const os::PRIVATE_DETAILS::native_char* p) { return wrap_listdir(os::listdir, p); });
    m.def("listdirF", [&](const os::PRIVATE_DETAILS::native_char* p) { return wrap_listdir(os::listdirF, p); });
    m.def("listdirD", [&](const os::PRIVATE_DETAILS::native_char* p) { return wrap_listdir(os::listdirD, p); });
    m.def("listdirH", [&](const os::PRIVATE_DETAILS::native_char* p) { return wrap_listdir(os::listdirH, p); });

    m.def("getcwd", []() {
        auto cwd = os::getcwd();
        return std::basic_string<os::PRIVATE_DETAILS::native_char>(cwd.data);
    });
    m.def("chwdir", &os::chwdir, py::call_guard<py::gil_scoped_release>());
    m.def("fd_rename", &os::fd_rename, py::call_guard<py::gil_scoped_release>());
    m.def("d_create", &os::d_create, py::call_guard<py::gil_scoped_release>());
    m.def("f_remove", &os::f_remove, py::call_guard<py::gil_scoped_release>());
    m.def("d_remove", &os::d_remove, py::call_guard<py::gil_scoped_release>());
}
