#include "cpp_internal.h"

#include <string.h>

/* Names of the standard library that programs use most, by the header that declares them. */
static const cx_std_names std_names[] = {
    { "iostream", 0, CXSTD_ANYWHERE, " cout cin cerr clog " },
    { "iostream", 0, CXSTD_CALLED, " getline " },
    { "ostream", 0, CXSTD_ANYWHERE, " endl flush ends " },
    { "string", 0, CXSTD_ANYWHERE, " string " },
    { "string", 0, CXSTD_CALLED, " to_string stoi stol stoll stoul stoull stof stod basic_string " },
    { "string_view", 0, CXSTD_ANYWHERE, " string_view " },
    { "sstream", 0, CXSTD_ANYWHERE, " stringstream istringstream ostringstream stringbuf " },
    { "fstream", 0, CXSTD_ANYWHERE, " ifstream ofstream fstream " },
    { "iomanip", 0, CXSTD_CALLED, " setw setprecision setfill setbase quoted put_time " },
    { "ios", 0, CXSTD_QUALIFIED, " fixed scientific hex oct dec boolalpha noboolalpha showpoint showpos left right internal ios " },
    { "vector", 0, CXSTD_CALLED, " vector " },
    { "array", 0, CXSTD_CALLED, " array " },
    { "deque", 0, CXSTD_CALLED, " deque " },
    { "list", 0, CXSTD_CALLED, " list " },
    { "forward_list", 0, CXSTD_CALLED, " forward_list " },
    { "map", 0, CXSTD_CALLED, " map multimap " },
    { "set", 0, CXSTD_CALLED, " set multiset " },
    { "unordered_map", 0, CXSTD_CALLED, " unordered_map unordered_multimap " },
    { "unordered_set", 0, CXSTD_CALLED, " unordered_set unordered_multiset " },
    { "stack", 0, CXSTD_CALLED, " stack " },
    { "queue", 0, CXSTD_CALLED, " queue priority_queue " },
    { "bitset", 0, CXSTD_CALLED, " bitset " },
    { "valarray", 0, CXSTD_CALLED, " valarray " },
    { "memory", 0, CXSTD_CALLED, " unique_ptr shared_ptr weak_ptr make_unique make_shared enable_shared_from_this allocator "
        "addressof static_pointer_cast " },
    { "functional", 0, CXSTD_CALLED, " function bind less greater less_equal greater_equal plus minus multiplies hash ref cref invoke "
        "not_fn mem_fn reference_wrapper equal_to " },
    { "algorithm", 0, CXSTD_CALLED, " sort stable_sort partial_sort nth_element is_sorted max min max_element min_element minmax "
        "minmax_element clamp find find_if find_if_not find_end find_first_of search count count_if copy "
        "copy_if copy_n copy_backward transform for_each for_each_n fill fill_n generate generate_n "
        "remove remove_if remove_copy remove_copy_if replace replace_if reverse reverse_copy rotate "
        "unique all_of any_of none_of equal mismatch lexicographical_compare lower_bound upper_bound "
        "equal_range binary_search merge inplace_merge includes set_union set_intersection set_difference "
        "set_symmetric_difference partition stable_partition partition_point next_permutation "
        "prev_permutation is_permutation shuffle sample push_heap pop_heap make_heap sort_heap is_heap "
        "swap_ranges iter_swap adjacent_find " },
    { "numeric", 0, CXSTD_CALLED, " accumulate iota inner_product partial_sum adjacent_difference reduce transform_reduce gcd lcm "
        "exclusive_scan inclusive_scan " },
    { "utility", 0, CXSTD_CALLED, " pair make_pair move forward swap exchange declval index_sequence make_index_sequence "
        "integer_sequence in_place as_const piecewise_construct " },
    { "tuple", 0, CXSTD_CALLED, " tuple make_tuple tie forward_as_tuple apply tuple_cat ignore " },
    { "optional", 0, CXSTD_CALLED, " optional nullopt make_optional " },
    { "variant", 0, CXSTD_CALLED, " variant visit get_if holds_alternative monostate " },
    { "any", 0, CXSTD_CALLED, " any any_cast make_any " },
    { "iterator", 0, CXSTD_CALLED, " back_inserter front_inserter inserter istream_iterator ostream_iterator istreambuf_iterator "
        "ostreambuf_iterator advance distance next prev iterator_traits reverse_iterator "
        "make_move_iterator " },
    { "limits", 0, CXSTD_CALLED, " numeric_limits " },
    { "random", 0, CXSTD_CALLED, " mt19937 mt19937_64 random_device uniform_int_distribution uniform_real_distribution "
        "normal_distribution bernoulli_distribution default_random_engine discrete_distribution "
        "minstd_rand " },
    { "chrono", 0, CXSTD_CALLED, " chrono " },
    { "ratio", 0, CXSTD_CALLED, " ratio milli micro nano " },
    { "complex", 0, CXSTD_CALLED, " complex polar " },
    { "charconv", 0, CXSTD_CALLED, " from_chars to_chars " },
    { "system_error", 0, CXSTD_CALLED, " error_code errc " },
    { "initializer_list", 0, CXSTD_CALLED, " initializer_list " },
    { "new", 0, CXSTD_CALLED, " nothrow " },
    { "type_traits", 0, CXSTD_CALLED, " enable_if enable_if_t is_same is_same_v is_integral is_integral_v is_floating_point "
        "is_floating_point_v is_arithmetic is_arithmetic_v is_base_of is_base_of_v is_pointer "
        "is_pointer_v conditional conditional_t decay decay_t remove_reference remove_reference_t "
        "remove_cv remove_cv_t remove_const remove_const_t invoke_result invoke_result_t is_convertible "
        "is_convertible_v void_t true_type false_type integral_constant underlying_type underlying_type_t "
        "common_type common_type_t is_constructible is_constructible_v is_enum is_enum_v is_class "
        "is_class_v " },
    { "cstdio", 1, CXSTD_CALLED, " printf scanf puts putchar getchar fprintf sprintf snprintf sscanf fopen fclose fread fwrite "
        "fgets fputs fputc fgetc fflush perror " },
    { "cstdlib", 1, CXSTD_CALLED, " malloc calloc realloc free exit abort atoi atol atof strtol strtoul strtod rand srand qsort "
        "bsearch getenv " },
    { "cstring", 1, CXSTD_CALLED, " strlen strcmp strncmp strcpy strncpy strcat strncat strchr strrchr strstr strtok strerror memcpy "
        "memmove memset memcmp memchr " },
    { "cmath", 1, CXSTD_CALLED, " sqrt cbrt pow sin cos tan asin acos atan atan2 sinh cosh tanh exp exp2 log log2 log10 floor ceil "
        "round trunc lround fabs fmod fmax fmin hypot isnan isinf " },
    { "cctype", 1, CXSTD_CALLED, " isalpha isdigit isalnum isspace isupper islower ispunct isprint isxdigit toupper tolower " },
    { "ctime", 1, CXSTD_CALLED, " time clock localtime gmtime strftime mktime difftime " },
    { "ctime", 1, CXSTD_ANYWHERE, " time_t clock_t " },
    { "cstdint", 1, CXSTD_ANYWHERE, " int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t " },
    { "cstddef", 1, CXSTD_ANYWHERE, " size_t ptrdiff_t " },
};

/* The entry that has name, or NULL. */
const cx_std_names *cx_find_std_name(const char *name)
{
    const size_t len = strlen(name);
    size_t i;
    for (i = 0u; i < sizeof(std_names) / sizeof(std_names[0]); ++i) {
        const char *at = std_names[i].names;
        for (; (at = strstr(at, name)) != NULL; ++at) {
            if (at[-1] == ' ' && at[len] == ' ') return &std_names[i];
        }
    }
    return NULL;
}
