/* Genuine GCC C++ linkonce text plus GNU COFF xdata/pdata section symbols. */
struct CoffInline {
    int value;
    /* Both members emit enough linkonce sections to exercise the indexed
       lookup, including the matching GCC unwind metadata. */
    template<int N> __attribute__((noinline,noclone,used)) int part()const{return value+N;}
    __attribute__((noinline,noclone,used)) int get()const{
        return part<2>() + part<5>() + part<10>() - 2 * value;
    }
};
#if defined(COFF_CPP_SECOND)
extern "C" int coff_cpp_second(int value){CoffInline object{value};return object.get();}
#else
extern "C" int coff_cpp_first(int value){CoffInline object{value};return object.get();}
#endif
