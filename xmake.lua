set_project("wasmcc")
set_version("0.1.0")
set_xmakever("2.8.0")

set_languages("c99")
set_warnings("all", "extra")
add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate")

option("WASMCC_WITH_CPP")
    set_default(false)
    set_showmenu(true)
    set_description("Build with C++ frontend support (wasmcc++)")
option_end()

target("wasmcc_core")
    set_kind("static")
    add_includedirs("core", {public = true})
    add_files("core/source/*.c", "core/pp/*.c", "core/ir/*.c", "core/wasm_emit/*.c", "core/wasm_link/*.c", "core/driver/*.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
target_end()

target("wasmcc_c")
    set_kind("static")
    add_deps("wasmcc_core")
    add_includedirs("lang/c", {public = true})
    add_files("lang/c/*.c")
target_end()

target("wasmcc")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c")
    add_files("cli/*.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()

target("wasmcc_tests")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c")
    add_files("tests/unit/test_core_source.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()

target("wasmcc_pp_tests")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c")
    add_files("tests/unit/test_core_pp.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()

target("wasmcc_c_tests")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c")
    add_files("tests/unit/test_c_frontend.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()

target("wasmcc_fuzz")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c")
    add_files("tests/unit/test_fuzz.c")
    if has_config("WASMCC_WITH_CPP") then
        add_defines("WASMCC_WITH_CPP=1")
    else
        add_defines("WASMCC_WITH_CPP=0")
    end
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()

target("wasmcc_cpp")
    set_kind("static")
    add_deps("wasmcc_core", "wasmcc_c")
    add_includedirs("lang/cpp", {public = true})
    add_files("lang/cpp/*.c")
target_end()

target("wasmcc++")
    set_kind("binary")
    add_deps("wasmcc_core", "wasmcc_c", "wasmcc_cpp")
    add_files("cli/*.c")
    add_defines("WASMCC_WITH_CPP=1")
    on_load(function (target)
        ---@diagnostic disable-next-line: undefined-field
        local tc = target:toolchain("zigcc")
        if tc then
            ---@diagnostic disable-next-line: redundant-parameter
            target:set("toolset", "ld", tc:config("toolset_cc"))
        end
    end)
target_end()
