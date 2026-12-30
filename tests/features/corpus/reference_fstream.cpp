// The file stream code that Zig leaves out of its WASI build of libc++; linked into the Clang reference only.
#include <fstream>

template class std::basic_filebuf<char>;
template class std::basic_ifstream<char>;
template class std::basic_ofstream<char>;
template class std::basic_fstream<char>;
