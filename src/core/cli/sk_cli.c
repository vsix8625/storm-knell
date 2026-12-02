#include "sk_array.h"
#include "vx_platform.h"
#include "vx_time.h"
#include "vx_util.h"
#include "vx_io.h"
#include "vx_fs.h"
#include "vx_cpu.h"
#include "sk_paths.h"
#include "sk_commands.h"
#include "sk_globals.h"
#include "config.h"
#include "sk_cli.h"
#include "sk_util.h"
#include "sk_cmd_strike.h"
#include "storm-knell.h"
#include "mem.h"

#include <stdlib.h>
#include <string.h>

// ----------------------------------------------------------------------------------------------------

// static bool is_subcmd(const char *arg);
static inline const char *sk_cmd_tostr(sk_cmd cmd);

static vx_status sk_opt_gen_vscode(struct sk_ctx *ctx);

// ----------------------------------------------------------------------------------------------------

static inline vx_status
opt_config_add_cc(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_set_var(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_logfile(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **argv);

static inline vx_status
opt_set_jobs(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_set_rpath(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_toggle_logging(struct sk_ctx *ctx, sk_cmd, sk_opt opt, i32 *i, i32, char **);

static inline vx_status
opt_set_bit(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **);

static vx_status opt_help(struct sk_ctx *ctx, sk_cmd, sk_opt, i32 *i, i32 argc, char **argv);

static inline vx_status
subcmd_surge_handler(struct sk_ctx *ctx, sk_cmd id, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_show_tips(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32 argc, char **argv);

static inline vx_status
opt_set_surge_tool(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **);

// ----------------------------------------------------------------------------------------------------

static inline vx_status subcmd_handler(struct sk_ctx *ctx, sk_cmd id, i32 *i, i32, char **)
{
    ctx->active_cmd |= id;

    (*i)++;
    return VX_OK;
}

static struct sk_subcmd_entry g_sk_subcmds[] = {
    {"strike", SK_CMD_STRIKE, subcmd_handler, "Parse Stormfile and build project (alias: build)"},
    {"surge", SK_CMD_SURGE, subcmd_surge_handler, "Run target (alias: run)"},
    {"clean", SK_CMD_CLEAN, subcmd_handler, "Remove build artifacts"},
    {"init", SK_CMD_INIT, subcmd_handler, "Initialize Storm-Knell in current directory"},
    {"purge", SK_CMD_PURGE, subcmd_handler, "Remove Storm-Knell from current directory"},
    {"cache", SK_CMD_CACHE, subcmd_handler, "View global cache size, or nuke"},
    {"status", SK_CMD_STATUS, subcmd_handler, "View project status"},
    {"config", SK_CMD_CONFIG, subcmd_handler, "Manage configuration"},
    {"autorun", SK_CMD_AUTORUN, subcmd_handler, "Run: strike(build) and surge(run)"},
    {"ss", SK_CMD_AUTORUN, subcmd_handler, "Alias for autorun"},
    {"k", SK_CMD_K, subcmd_handler, "Run: clean --full strike --profile status surge"},
    {nullptr, SK_CMD_NONE, nullptr, nullptr},
};

static struct sk_opt_entry g_sk_opts[] = {
    // globals - owner = SK_CMD_NONE
    {"--verbose", SK_CMD_NONE, SK_OPT_VERBOSE, opt_toggle_logging, "Enable verbose logging"},
    {"--silent", SK_CMD_NONE, SK_OPT_SILENT, opt_toggle_logging, "Suppress stdout logs"},
    {"--version", SK_CMD_NONE, SK_OPT_VERSION, opt_set_bit, "Print version and exit"},
    {"--help", SK_CMD_NONE, SK_OPT_HELP, opt_help, "Print help and exit"},
    {"--force", SK_CMD_NONE, SK_OPT_FORCE, opt_set_bit, "Force action"},
    {"--profile", SK_CMD_NONE, SK_OPT_PROFILE, opt_set_bit, "Enable profiling"},
    {"--memstat", SK_CMD_NONE, SK_OPT_MEMSTAT, opt_set_bit, "Print memory statistics"},
    {"--vscode", SK_CMD_NONE, SK_OPT_VSCODE, opt_set_bit, "Generate VS Code tasks.json"},
    {"--logfile", SK_CMD_NONE, SK_OPT_LOGFILE, opt_logfile, "Redirect logs to file"},

    {"--add-cc",
     SK_CMD_CONFIG,
     SK_OPT_CONFIG_ADD_CC,
     opt_config_add_cc,
     "Add compiler path to configuration"},

    {"--show-tips",
     SK_CMD_CONFIG,
     SK_OPT_CONFIG_SHOW_TIPS,
     opt_show_tips,
     "Toogle tips, anything other than (true or 1) will default to false (eg: sk config "
     "--show-tips=1)"},

    {"-C", SK_CMD_NONE, SK_OPT_RUN_FROM_PATH, opt_set_rpath, "Change working directory"},
    {"-j", SK_CMD_NONE, SK_OPT_THREADS, opt_set_jobs, "Set max parallel jobs"},
    {"-h", SK_CMD_NONE, SK_OPT_HELP, opt_help, "Print help and exit"},
    // ----------------------------------------------------------------------------------------------------

    // ----------------------------------------------------------------------------------------------------
    // owner = SK_CMD_STRIKE
    {"--dry", SK_CMD_STRIKE, SK_OPT_STRIKE_DRY, opt_set_bit, "Dry run"},
    {"--gen-cmds", SK_CMD_STRIKE, SK_OPT_GEN_CMDS, opt_set_bit, "Generate compile_commands.json"},
    {"--gen-tags", SK_CMD_STRIKE, SK_OPT_STRIKE_GEN_TAGS, opt_set_bit, "Generate tags"},
    {"--gen-asm", SK_CMD_STRIKE, SK_OPT_STRIKE_GEN_ASM, opt_set_bit, "Generate assembly files"},
    {"--token-dump", SK_CMD_STRIKE, SK_OPT_TOK_DUMP, opt_set_bit, "Show Stormfile tokens"},
    {"--node-dump", SK_CMD_STRIKE, SK_OPT_NODE_DUMP, opt_set_bit, "Show Stormfile nodes"},
    {"--eval-dump", SK_CMD_STRIKE, SK_OPT_EVAL_DUMP, opt_set_bit, "Show Stormfile eval"},
    {"--set", SK_CMD_STRIKE, SK_OPT_SETVAR, opt_set_var, "Inject boolean variable into eval"},

    // ----------------------------------------------------------------------------------------------------

    // ----------------------------------------------------------------------------------------------------
    // owner = SK_CMD_SURGE
    {"--tool",
     SK_CMD_SURGE,
     SK_OPT_SURGE_TOOL,
     opt_set_surge_tool,
     "Run target under a tool: --tool=<name>[::arg...]"},

    // ----------------------------------------------------------------------------------------------------
    // owner = SK_CMD_CACHE
    {"--nuke", SK_CMD_CACHE, SK_OPT_CACHE_NUKE, opt_set_bit, "Clean cache"},
    // ----------------------------------------------------------------------------------------------------

    // owner = SK_CMD_CLEAN
    {"--full", SK_CMD_CLEAN, SK_OPT_CLEAN_FULL, opt_set_bit, "Include cached project objects"},

    // ----------------------------------------------------------------------------------------------------
    {"(init)", SK_CMD_INIT, SK_OPT_NONE, nullptr, "sk init"},

    {nullptr, SK_CMD_NONE, SK_OPT_NONE, nullptr, nullptr},
};

//----------------------------------------------------------------------------------------------------

// static bool is_subcmd(const char *arg)
// {
//     for (size_t i = 0; g_sk_subcmds[i].name; i++)
//     {
//         if (strcmp(arg, g_sk_subcmds[i].name) == 0)
//         {
//             return true;
//         }
//     }
//
//     return false;
// }

static void strip_trailing_sep(char *path)
{
    size_t len = strlen(path);
    while (len > 1 && (path[len - 1] == VX_PATH_SEP))
    {
        path[--len] = CHAR_NULTERM;
    }
}

//----------------------------------------------------------------------------------------------------

static vx_status parse_subcmds(struct sk_ctx *ctx, i32 argc, char **argv)
{
    if (argc == 1)
    {
        vx_log("Usage: sk <subcmd> [opt] (sk --help for more information)");
    }

    for (i32 i = 1; i < argc;)
    {
        const char *arg = argv[i];

        bool matched = false;

        if (arg[0] == CHAR_MINUS)
        {
            i++;
            continue;
        }

        // aliases
        const char *resolved_cmd = arg;
        if (strcmp(arg, "build") == 0)
        {
            resolved_cmd = "strike";
        }
        else if (strcmp(arg, "run") == 0)
        {
            resolved_cmd = "surge";
        }

        for (size_t j = 0; g_sk_subcmds[j].name; j++)
        {
            if (strcmp(resolved_cmd, g_sk_subcmds[j].name) == 0)
            {
                if (g_sk_subcmds[j].fn == nullptr ||
                    g_sk_subcmds[j].fn(ctx, g_sk_subcmds[j].id, &i, argc, argv) != VX_OK)
                {
                    vx_errlog("Subcommand: %s exit abnormally", arg);
                    return VX_ERROR;
                }

                matched = true;
                break;
            }
        }

        if (!matched)
        {
            i++;
            continue;
        }
    }

    return VX_OK;
}

static vx_status parse_opts(struct sk_ctx *ctx, i32 argc, char **argv)
{
    for (i32 i = 1; i < argc;)
    {
        if (ctx->surge_passthrough_argv != nullptr && &argv[i] >= ctx->surge_passthrough_argv)
        {
            break;
        }

        const char *arg = argv[i];

        if (arg[0] == CHAR_MINUS)
        {
            bool match = false;

            for (size_t j = 0; g_sk_opts[j].name; j++)
            {
                const char *opt = g_sk_opts[j].name;

                size_t opt_len = strlen(opt);

                if (arg[1] == CHAR_MINUS)
                {
                    match = strcmp(arg, opt) == 0;
                    if (!match)
                    {
                        match = (strncmp(arg, opt, opt_len) == 0 && arg[opt_len] == CHAR_EQUAL);
                    }
                }
                else
                {
                    match = strncmp(arg, opt, opt_len) == 0;
                }

                if (match)
                {
                    bool is_global = (g_sk_opts[j].owner == SK_CMD_NONE);
                    bool is_owned  = (ctx->active_cmd & g_sk_opts[j].owner);

                    if (!is_global && !is_owned)
                    {
                        vx_warn("Option: '%s' requires '%s' command",
                                arg,
                                sk_cmd_tostr(g_sk_opts[j].owner));

                        i++;
                        match = true;
                        continue;
                    }

                    if (g_sk_opts[j].fn == nullptr ||
                        g_sk_opts[j].fn(ctx, g_sk_opts[j].owner, g_sk_opts[j].id, &i, argc, argv) !=
                            VX_OK)
                    {
                        vx_errlog("Option: %s failed", arg);
                        return VX_ERROR;
                    }

                    match = true;
                    break;
                }
            }

            if (!match)
            {
                vx_errlog("Unknown option: %s", arg);
                i++;
                continue;
            }
        }
        else
        {
            i++;
        }
    }

    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

static vx_status cli_execute(struct sk_ctx *ctx)
{
    if (ctx == nullptr)
    {
        return VX_ERROR;
    }
    // ----------------------------------------------------------------------------------------------------
    // global config

    sk_cache_config_init_global(&ctx->ccfg);

    // ----------------------------------------------------------------------------------------------------
    // NOTE: order matters here

    if (ctx->active_opt & SK_OPT_SILENT)
    {
        vx_log_set_level(VX_LOG_QUIET);
    }

    if (ctx->active_opt & SK_OPT_VSCODE)
    {
        if (sk_opt_gen_vscode(ctx) != VX_OK)
        {
            vx_warn("Failed to generate .vscode");
        }
    }

    if (ctx->active_cmd & SK_CMD_K)
    {
        ctx->active_cmd |= (SK_CMD_STRIKE | SK_CMD_CLEAN | SK_CMD_STATUS | SK_CMD_SURGE);
        ctx->active_opt |= (SK_OPT_CLEAN_FULL | SK_OPT_PROFILE);
    }

    if (ctx->active_cmd & SK_CMD_AUTORUN)
    {
        ctx->active_cmd |= (SK_CMD_STRIKE | SK_CMD_SURGE);
        ctx->active_opt |= SK_OPT_PROFILE;
    }

    vx_ticks total_time = {0};
    if (ctx->active_opt & SK_OPT_PROFILE)
    {
        vx_sbuf_append(&g_sk_profile_sbuf, "====== Profiler ======\n");
        vx_ticks_start(&total_time);
    }

    //    if (ctx->active_cmd & SK_CMD_CONFIG)
    //    {
    //        if (sk_cmd_config_fn(ctx) != VX_OK)
    //        {
    //            vx_warn("Config function exited abnormally");
    //        }
    //    }

    vx_dbglog("active_cmd: 0x%08lX", ctx->active_cmd);
    vx_dbglog("active_opt: 0x%08lX", ctx->active_opt);

    if (ctx->active_opt & SK_OPT_VERSION)
    {
        vx_printf("storm-knell: v%s (git: %s)\n", SK_VERSION_STRING, SK_GIT_DESCRIBE);

        sk_shutdown();
        exit(VX_EXIT_SUCCESS);
    }

    if (ctx->active_cmd & SK_CMD_INIT)
    {
        sk_cmd_init_fn(ctx);

        if (ctx->active_cmd & SK_CMD_PURGE)
        {
            vx_warn("init and purge used together, purge ignored");
            ctx->active_cmd &= ~SK_CMD_PURGE;
        }
    }

    // sk purge
    if (ctx->active_cmd & SK_CMD_PURGE)
    {
        if ((ctx->active_cmd & SK_CMD_STRIKE) || (ctx->active_cmd & SK_CMD_SURGE))
        {
            vx_warn("Aborted purge: cannot nuke a project while building or running");
            ctx->active_cmd &= ~SK_CMD_PURGE;
        }
        else
        {
            ctx->active_cmd |= SK_CMD_CLEAN;
            ctx->active_opt |= SK_OPT_CLEAN_FULL;

            bool is_both_flags =
                (ctx->active_cmd & (SK_CMD_CLEAN | SK_CMD_PURGE)) == (SK_CMD_CLEAN | SK_CMD_PURGE);

            if (is_both_flags)
            {
                sk_cmd_purge_fn(ctx);
            }
        }
    }

    // sk clean
    if (ctx->active_cmd & SK_CMD_CLEAN && !(ctx->active_cmd & SK_CMD_PURGE))
    {
        if (sk_cmd_clean_fn(ctx) != VX_OK)
        {
            return VX_ERROR;
        }
    }

    if (ctx->active_cmd & SK_CMD_STRIKE)
    {
        if (sk_cmd_strike_fn(ctx) != VX_OK)
        {
            return VX_ERROR;
        }
    }

    if (ctx->active_cmd & SK_CMD_SURGE)
    {
        if (sk_cmd_surge_fn(ctx) != VX_OK)
        {
            return VX_ERROR;
        }
    }

    if (ctx->active_cmd & SK_CMD_STATUS)
    {
        sk_cmd_status_fn(ctx);
    }

    if (ctx->active_cmd & SK_CMD_CACHE)
    {
        return sk_cmd_cache_fn(ctx);
    }

    if (ctx->active_opt & SK_OPT_PROFILE)
    {
        vx_ticks_end(&total_time);
        char  elapsed[VX_BUF_SIZE_32];
        char *elapsed_fmt = vx_ticks_format(&total_time, elapsed, sizeof(elapsed));
        vx_sbuf_append(&g_sk_profile_sbuf,
                       "======================\n"
                       "Total: %s\n",
                       elapsed_fmt);

        vx_sbuf_append(&g_sk_profile_sbuf, "======================\n");
        vx_printf("%s", g_sk_profile_buf);
    }
    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

vx_status sk_cli_driver(struct sk_ctx *ctx, i32 argc, char **argv)
{
    if (ctx == nullptr || argv == nullptr)
    {
        return VX_ERROR;
    }

    ctx->cores = vx_cpu_get_nproc();

    // --set=
    ctx->setvars = sk_arena_array_create(g_sk_arena, SK_CLI_MAX_SET_FLAG);

    if (parse_subcmds(ctx, argc, argv) != VX_OK)
    {
        return VX_ERROR;
    }

    if (parse_opts(ctx, argc, argv) != VX_OK)
    {
        return VX_ERROR;
    }

    if (cli_execute(ctx) != VX_OK)
    {
        return VX_ERROR;
    }

    if (ctx->active_opt & SK_OPT_MEMSTAT)
    {
        mem_arena_log_stats(g_sk_arena);
        mem_heap_print_stats(nullptr);
    }

    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

static inline vx_status
opt_set_jobs(struct sk_ctx *ctx, sk_cmd, sk_opt opt, i32 *i, i32 argc, char **argv)
{
    ctx->active_opt |= opt;

    char *arg = argv[*i];

    u32 threads = 0;

    if (strncmp(arg, "-j", 2) == 0)
    {
        if (arg[2] != CHAR_NULTERM)
        {
            threads = (u32) atoi(&arg[2]);

            *i += 1;
        }
        else if (*i + 1 < argc && sk_util_is_digit(argv[*i + 1][0]))
        {
            threads = (u32) atoi(argv[*i + 1]);

            *i += 2;
        }
        else
        {
            threads = 0;

            *i += 1;
        }

        ctx->threads = threads;

        return VX_OK;
    }

    return VX_ERROR;
}

//----------------------------------------------------------------------------------------------------

static inline bool sk_is_path_valid(const char *path)
{
    if (path == nullptr || path[0] == CHAR_NULTERM)
    {
        return false;
    }

    if (path[0] == CHAR_MINUS)
    {
        return false;
    }

    return true;
}

static inline vx_status
opt_show_tips(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **argv)
{
    ctx->active_cmd |= owner;
    ctx->active_opt |= opt;

    char *arg = argv[*i];
    char *eq  = strchr(arg, CHAR_EQUAL);

    if (eq == nullptr || eq[1] == CHAR_NULTERM)
    {
        return VX_ERROR;
    }

    (*i)++;
    if (strcmp(eq + 1, "true") == 0 || strcmp(eq + 1, "1") == 0)
    {
        sk_util_show_tips(true);
        vx_log("Tips turned on");
    }
    else
    {
        sk_util_show_tips(false);
        vx_log("Tips turned off");
    }

    return VX_OK;
}

static inline vx_status
opt_set_rpath(struct sk_ctx *ctx, sk_cmd, sk_opt opt, i32 *i, i32 argc, char **argv)
{
    ctx->active_opt |= opt;

    char *arg      = argv[*i];
    char *tmp_path = nullptr;

    if (arg[2] != CHAR_NULTERM)
    {
        tmp_path = &arg[2];
        (*i)++;
    }
    else if (*i + 1 < argc)
    {
        (*i)++;
        tmp_path = argv[*i];
    }

    if (!sk_is_path_valid(tmp_path))
    {
        vx_errlog("Invalid or missing directory path for -C: '%s'", tmp_path);
        return VX_ERROR;
    }

    strip_trailing_sep(tmp_path);

    char *abs_path = mem_arena_alloc(g_sk_arena, VX_PATH_MAX);

    if (vx_fs_is_abspath(tmp_path))
    {
        snprintf(abs_path, VX_PATH_MAX, "%s", tmp_path);
    }
    else
    {
        const char *cwd = vx_getcwd_fn();

        i32 len = snprintf(abs_path, VX_PATH_MAX, "%s%s%s", cwd, VX_PATH_SEP_STR, tmp_path);

        if (len < 0 || (size_t) len >= VX_PATH_MAX)
        {
            vx_errlog("Path resolution exceeded maximum path length!");
            return VX_ERROR;
        }
    }

    ctx->rpath = abs_path;
    vx_dbglog("rpath set to: %s", abs_path);

    return VX_OK;
}

static inline vx_status
opt_toggle_logging(struct sk_ctx *ctx, sk_cmd, sk_opt opt, i32 *i, i32, char **)
{
    if (opt == SK_OPT_VERBOSE)
    {
        ctx->active_opt &= ~SK_OPT_SILENT;
        ctx->active_opt |= SK_OPT_VERBOSE;
    }
    else if (opt == SK_OPT_SILENT)
    {
        ctx->active_opt &= ~SK_OPT_VERBOSE;
        ctx->active_opt |= SK_OPT_SILENT;
    }

    (*i)++;
    return VX_OK;
}

static inline vx_status
opt_set_bit(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **)
{
    ctx->active_cmd |= owner;
    ctx->active_opt |= opt;

    (*i)++;
    return VX_OK;
}

static i32 shell_split(const char *in, char *buf, char **argv, i32 max_args)
{
    if (in == nullptr || argv == nullptr) return -1;

    i32   argc    = 0;
    char *w       = buf;
    bool  in_word = false;
    char  quote   = 0;

    for (const char *p = in;; p++)
    {
        char c = *p;

        if (quote == CHAR_SINGLE_QUOTE)
        {
            if (!c) return -1;

            if (c == CHAR_SINGLE_QUOTE)
            {
                quote = 0;
            }
            else
            {
                *w++ = c;
            }
        }
        else if (quote == CHAR_DOUBLE_QUOTE)
        {
            if (!c) return -1;

            if (c == CHAR_DOUBLE_QUOTE)
            {
                quote = 0;
            }
            else if (c == CHAR_BACKSLASH && p[1] && strchr("\"\\$`", p[1]))
            {
                *w++ = *++p;
            }
            else
            {
                *w++ = c;
            }
        }
        else if (c == CHAR_NULTERM || isspace((u8) c))
        {
            if (in_word)
            {
                *w++    = CHAR_NULTERM;
                in_word = false;
            }

            if (!c) break;
        }
        else
        {
            if (!in_word)
            {
                if (argc >= max_args - 1) return -1;
                argv[argc++] = w;
                in_word      = true;
            }

            if (c == CHAR_SINGLE_QUOTE || c == CHAR_DOUBLE_QUOTE)
            {
                quote = c;
            }
            else if (c == CHAR_BACKSLASH)
            {
                if (!p[1]) return -1;

                *w++ = *++p;
            }
            else
            {
                *w++ = c;
            }
        }
    }

    argv[argc] = nullptr;
    return argc;
}

static inline vx_status
opt_set_surge_tool(struct sk_ctx *ctx, sk_cmd, sk_opt opt, i32 *i, i32, char **argv)
{
    if (!(ctx->active_cmd & SK_CMD_SURGE))
    {
        vx_errlog("Option: '--tool' requires 'surge/run' command");
        return VX_ERROR;
    }

    if (ctx->active_opt & opt)
    {
        vx_errlog("Option: '--tool' may only be given once");
        return VX_ERROR;
    }

    ctx->active_opt |= opt;

    char *arg = argv[*i];
    char *eq  = strchr(arg, CHAR_EQUAL);

    if (eq == nullptr || eq[1] == CHAR_NULTERM)
    {
        vx_errlog("Option: '--tool' requires a tool name");
        return VX_ERROR;
    }

    char *tool_opt = eq + 1;

    char *buf = mem_arena_alloc(g_sk_arena, strlen(tool_opt) + 1);
    char *tmp[SK_MAX_SURGE_TOOL_ARGS + 1];

    i32 n = shell_split(tool_opt, buf, tmp, SK_MAX_SURGE_TOOL_ARGS + 1);

    if (n < 0)
    {
        vx_errlog("Option: '--tool' bad quoting or too many arguments (max %d)",
                  SK_MAX_SURGE_TOOL_ARGS);
        return VX_ERROR;
    }

    if (n == 0)
    {
        vx_errlog("Option: '--tool' requires a tool name");  // e.g. --tool=" "
        return VX_ERROR;
    }

    memcpy(ctx->surge_tool.args, tmp, (size_t) n * sizeof *tmp);
    ctx->surge_tool.name       = ctx->surge_tool.args[0];
    ctx->surge_tool.args_count = (u32) n;

    (*i)++;
    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

static inline vx_status
subcmd_surge_handler(struct sk_ctx *ctx, sk_cmd id, i32 *i, i32 argc, char **argv)
{
    ctx->active_cmd |= id;
    (*i)++;

    if (*i < argc && argv[*i][0] != CHAR_MINUS && strcmp(argv[*i], ":::") != 0)
    {
        ctx->surge_target = argv[*i];
        (*i)++;
    }

    if (*i < argc && strcmp(argv[*i], ":::") == 0)
    {
        (*i)++;
        ctx->surge_passthrough_argv = &argv[*i];
        ctx->surge_passthrough_argc = argc - *i;

        *i = argc;
    }

    vx_dbglog("%s: ARGC = %d", __func__, ctx->surge_passthrough_argc);
    return VX_OK;
}

// help

struct sk_deep_help_entry
{
    sk_cmd      cmd_mask;
    const char *extended;
};

static const struct sk_deep_help_entry g_sk_deep_helps[] = {
    {SK_CMD_STRIKE,
     "Usage: sk strike [options]\n\n"
     "Details:\n"
     "  Parses the Stormfile in the current directory and executes the dependency graph\n"
     "  to compile targets.\n"
     "  \n\n"
     "Examples:\n"
     "  sk strike -jN         Global opt: Allow N jobs at onces.\n"
     "  sk strike --gen-cmds Generate compile_commands.json in working directory.\n"
     "  sk strike --dry       Validates the Stormfile parsing without starting compilation."},

    {SK_CMD_SURGE,
     "Usage: sk [--tool=<tool>[::tool_args...]] surge [target] [::: arguments...]\n\n"
     "Details:\n"
     "  Executes a compiled binary target. It reads 'manifest.bin' (generated\n"
     "  by 'strike' inside the .storm directory) to locate valid outputs.\n\n"
     "  If no target is specified, surge spawns the most recently compiled executable.\n\n"
     "  Use the ':::' separator to pass raw flags or options to the spawned process.\n"
     "  Everything after ':::' bypasses Storm-Knell's parser and is appended to the\n"
     "  spawned process's argv array.\n\n"
     "  Use --tool to run the target under an external tool (nm, valgrind, perf,\n"
     "  gdb, ...). Tool arguments are separated by '::' so single colons stay\n"
     "  literal (e.g. cycles:u). The tool command line is built as:\n\n"
     "    <tool> [tool_args...] <target_path> [::: arguments...]\n\n"
     "  Arguments after ':::' are appended after the target path. Whether they reach\n"
     "  the target depends on the tool: valgrind forwards them, nm treats them as\n"
     "  its own options. In tool mode the target may be any kind, including\n"
     "  libraries, so inspectors like nm and objdump work too.\n\n"
     "Examples:\n"
     "  sk surge                          Spawns the last successfully built target.\n"
     "  sk surge foo                      Spawns the target named 'foo'.\n"
     "  sk surge foo ::: -arg1 --flags    Spawns 'foo' and forwards '-arg1 --flags' directly to "
     "it.\n"
     "  sk --tool=nm surge foo            Lists symbols of 'foo'.\n"
     "  sk --tool=valgrind::--leak-check=full surge foo ::: -arg1\n"
     "                                    Runs 'foo -arg1' under valgrind.\n"
     "  sk --tool=perf::stat::-e::cycles:u surge\n"
     "                                    Counts user cycles of the last built target.\n"},

    {SK_CMD_INIT,
     "Usage: sk init [options]\n\n"
     "Details:\n"
     "  Creates a base 'Stormfile' and the local '.storm/' tracking directory.\n"
     "  If the target directory path does not exist, Storm-Knell will create it.\n\n"
     "Examples:\n"
     "  sk init                          Initializes the current directory.\n"
     "  sk init --force                  Overwrites and resets existing .storm directory\n"
     "  sk init -C <path>                Initializes inside the specified path."},

    {SK_CMD_PURGE,
     "Usage: sk purge [options]\n\n"
     "Details:\n"
     "  Removes 'Stormfile' and deletes the '.storm/' directory completely.\n"
     "  NOTE: This only removes files owned by sk; it will never delete your parent\n"
     "  project directories.\n\n"
     "Examples:\n"
     "  sk purge                         Purges sk files from the current directory.\n"
     "  sk purge -C <path>               Purges sk files from the specified path."},

    {SK_CMD_CACHE,
     "Usage: sk cache [options]\n\n"
     "Details:\n"
     "  Displays the total disk space used by the global object cache.\n"
     "  Use '--nuke' to clear out the cached objects and reset the directory size.\n\n"
     "Examples:\n"
     "  sk cache                         Show global cache size and object count.\n"
     "  sk cache --nuke                  Deletes all objects stored in the global cache."},

    {SK_CMD_STATUS,
     "Usage: sk status\n\n"
     "Details:\n"
     "  Reads 'manifest.bin' to show the state of the last build.\n"
     "  Displays which targets are compiled, up to date, or missing.\n\n"
     "Examples:\n"
     "  sk status"},

    {SK_CMD_CLEAN,
     "Usage: sk clean\n\n"
     "Details:\n"
     "  Deletes local build artifacts (object files and binaries) tracked in 'manifest.bin'.\n"
     "  Unlike 'cache --nuke', this only affects the current project's outputs.\n\n"
     "Examples:\n"
     "  sk clean"},

    {SK_CMD_NONE, nullptr}};

static vx_status opt_help(struct sk_ctx *ctx, sk_cmd, sk_opt, i32 *i, i32 argc, char **argv)
{
    sk_cmd focus = ctx->active_cmd;

    for (i32 k = *i + 1; k < argc; k++)
    {
        if (argv[k][0] == CHAR_MINUS)
        {
            continue;
        }
        for (i32 m = 0; g_sk_subcmds[m].name; m++)
        {
            if (strcmp(argv[k], g_sk_subcmds[m].name) == 0)
            {
                focus |= g_sk_subcmds[m].id;
            }
        }
    }

    vx_printf("==================================================\n");
    vx_printf("Storm-Knell: v.%s\n", SK_VERSION_STRING);
    vx_printf("==================================================\n");

    if (focus == SK_CMD_NONE)
    {
        vx_printf("Commands:\n");
        for (i32 k = 0; g_sk_subcmds[k].name; k++)
        {
            vx_printf("  %-10s %s\n", g_sk_subcmds[k].name, g_sk_subcmds[k].desc);
        }
        vx_printf("\nGlobal options:\n");
    }
    else
    {
        vx_printf("Command: ");
        i32 found_count = 0;
        for (i32 k = 0; g_sk_subcmds[k].name; k++)
        {
            if (focus & g_sk_subcmds[k].id)
            {
                vx_printf("%s%s", found_count > 0 ? " + " : "", g_sk_subcmds[k].name);
                found_count++;
            }
        }
        vx_printf("\n\nOptions:\n");
    }

    u64 printed_mask = 0;

    for (i32 j = 0; g_sk_opts[j].name; j++)
    {
        sk_opt current_id = g_sk_opts[j].id;

        if (printed_mask & current_id)
        {
            continue;
        }

        bool is_global     = (g_sk_opts[j].owner == SK_CMD_NONE);
        bool matches_focus = (g_sk_opts[j].owner & focus);

        if ((focus == SK_CMD_NONE && is_global) || (focus != SK_CMD_NONE && matches_focus))
        {
            char name_buf[64] = {0};
            strcat(name_buf, g_sk_opts[j].name);

            for (i32 alias = j + 1; g_sk_opts[alias].name; alias++)
            {
                if (g_sk_opts[alias].id == current_id)
                {
                    strcat(name_buf, ", ");
                    strcat(name_buf, g_sk_opts[alias].name);
                }
            }

            vx_printf("  %-20s %s\n", name_buf, g_sk_opts[j].desc);
            printed_mask |= current_id;  // Mark as done
        }
    }

    if (focus != SK_CMD_NONE)
    {
        for (i32 d = 0; g_sk_deep_helps[d].extended; d++)
        {
            if (g_sk_deep_helps[d].cmd_mask & focus)
            {
                vx_printf("\n--------------------------------------------------\n");
                vx_printf("%s\n", g_sk_deep_helps[d].extended);
            }
        }
    }

    sk_shutdown();
    exit(0);
}

static bool ctx_var_is_set(struct sk_ctx *ctx, const char *name)
{
    return sk_arena_array_contains(ctx->setvars, name);
}

static inline vx_status
opt_set_var(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **argv)
{
    ctx->active_cmd |= owner;
    ctx->active_opt |= opt;

    char *arg = argv[*i];
    char *eq  = strchr(arg, CHAR_EQUAL);

    if (eq == nullptr || eq[1] == CHAR_NULTERM)
    {
        return VX_ERROR;
    }
    char *name = mem_arena_strdup(g_sk_arena, eq + 1);

    if (ctx_var_is_set(ctx, name))
    {
        vx_warn("--set=%s already set, ignored", name);
        (*i)++;
        return VX_OK;
    }

    sk_arena_array_push(ctx->setvars, name);

    (*i)++;
    return VX_OK;
}

static inline vx_status
opt_logfile(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **argv)
{
    ctx->active_cmd |= owner;
    ctx->active_opt |= opt;

    char *arg = argv[*i];
    char *eq  = strchr(arg, CHAR_EQUAL);

    if (eq == nullptr || eq[1] == CHAR_NULTERM)
    {
        return VX_ERROR;
    }
    char *path = eq + 1;

    vx_log("Logs redirected to: %s", path);

    if (freopen(path, "w", stdout) == nullptr)
    {
        return VX_ERROR;
    }

    if (dup2(VX_FILENO(stdout), VX_FILENO(stderr)) < 0)
    {
        return VX_ERROR;
    }

    // unbuffered logging
    setvbuf(stdout, nullptr, _IONBF, 0);

    (*i)++;
    return VX_OK;
}

static inline vx_status
opt_config_add_cc(struct sk_ctx *ctx, sk_cmd owner, sk_opt opt, i32 *i, i32, char **argv)
{
    ctx->active_cmd |= owner;
    ctx->active_opt |= opt;

    char *arg = argv[*i];
    char *eq  = strchr(arg, CHAR_EQUAL);

    if (eq == nullptr || eq[1] == CHAR_NULTERM)
    {
        return VX_ERROR;
    }

    char *path_val = eq + 1;

    if (!vx_fs_is_abspath(path_val))
    {
        vx_warn("Option: '--add-cc' expects absolute path");
        return VX_ERROR;
    }

    if (sk_config_add_cc_path(path_val) != VX_OK)
    {
        return VX_ERROR;
    }

    (*i)++;
    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

static const char *g_sk_subcmds_list[] = {
    [SK_CMD_NONE]    = "none",
    [SK_CMD_STRIKE]  = "strike",
    [SK_CMD_SURGE]   = "surge",
    [SK_CMD_PURGE]   = "purge",
    [SK_CMD_CLEAN]   = "clean",
    [SK_CMD_CONFIG]  = "config",
    [SK_CMD_CACHE]   = "cache",
    [SK_CMD_INIT]    = "init",
    [SK_CMD_STATUS]  = "status",
    [SK_CMD_AUTORUN] = "autorun",
};

static inline const char *sk_cmd_tostr(sk_cmd cmd)
{
    const char *s = g_sk_subcmds_list[cmd];
    return s ? s : "undefined";
}

//----------------------------------------------------------------------------------------------------

static vx_status sk_opt_gen_vscode(struct sk_ctx *ctx)
{
    char exe_path[VX_PATH_MAX];

    if (vx_platform_get_self_exe(exe_path, sizeof(exe_path)) != VX_OK)
    {
        VX_ASSERT_LOG("failed to resolve absolute binary path");
        return VX_ERROR;
    }

    const char *rpath      = ctx->rpath ? ctx->rpath : vx_getcwd_fn();
    const char *vscode_dir = sk_path_join(g_sk_arena, rpath, ".vscode");
    const char *tasks_json = sk_path_join(g_sk_arena, vscode_dir, "tasks.json");

    if (vx_mkdir_p(vscode_dir) != VX_OK)
    {
        vx_errlog("Could not create .vscode directory");
        return VX_ERROR;
    }

    FILE *f = fopen(tasks_json, "w");

    if (f == nullptr)
    {
        vx_errlog("could not create file: %s", tasks_json);
        return VX_ERROR;
    }

    fprintf(f, "{\n");
    fprintf(f, "    \"version\": \"2.0.0\",\n");
    fprintf(f, "    \"tasks\": [\n");

    fprintf(f, "        {\n");
    fprintf(f, "            \"label\": \"Storm-Knell: Strike\",\n");
    fprintf(f, "            \"type\": \"shell\",\n");
    fprintf(f, "            \"command\": \"%s strike\",\n", exe_path);
    fprintf(f, "            \"options\": {\n");
    fprintf(f, "                \"cwd\": \"${workspaceFolder}\"\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"group\": {\n");
    fprintf(f, "                \"kind\": \"build\",\n");
    fprintf(f, "                \"isDefault\": true\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"presentation\": {\n");
    fprintf(f, "                \"echo\": true,\n");
    fprintf(f, "                \"reveal\": \"always\",\n");
    fprintf(f, "                \"focus\": true,\n");
    fprintf(f, "                \"panel\": \"shared\",\n");
    fprintf(f, "                \"showReuseMessage\": false,\n");
    fprintf(f, "                \"clear\": true\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"problemMatcher\": \"$gcc\"\n");
    fprintf(f, "        },\n");  // Comma separates objects inside the array

    fprintf(f, "        {\n");
    fprintf(f, "            \"label\": \"Storm-Knell: Surge\",\n");
    fprintf(f, "            \"type\": \"shell\",\n");
    fprintf(f, "            \"command\": \"%s surge\",\n", exe_path);
    fprintf(f, "            \"options\": {\n");
    fprintf(f, "                \"cwd\": \"${workspaceFolder}\"\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"group\": {\n");
    fprintf(f, "                \"kind\": \"test\",\n");
    fprintf(f, "                \"isDefault\": true\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"presentation\": {\n");
    fprintf(f, "                \"echo\": true,\n");
    fprintf(f, "                \"reveal\": \"always\",\n");
    fprintf(f, "                \"focus\": true,\n");
    fprintf(f, "                \"panel\": \"shared\",\n");
    fprintf(f, "                \"showReuseMessage\": false,\n");
    fprintf(f, "                \"clear\": true\n");
    fprintf(f, "            },\n");
    fprintf(f, "            \"problemMatcher\": \"$gcc\"\n");
    fprintf(f, "        }\n");

    fprintf(f, "    ]\n");
    fprintf(f, "}\n");

    fclose(f);

    vx_log("Generated workspace build task successfully.");
    return VX_OK;
}

//----------------------------------------------------------------------------------------------------

/*
 * STORM-KNELL CLI PARSER ARCHITECTURE
 * -----------------------------------
 * The CLI uses a three-phase state-machine approach:
 *
 * 1. SUBCMD PASS:
 *    Iterates through g_sk_subcmds. If a match is found, the handler sets a
 *    bit in ctx->active_cmd. Subcommands are identified as strings NOT
 *    starting with '-'.
 *
 * 2. OPTION PASS:
 *    Iterates through g_sk_opts. Validates that the current 'arg' starts with '-'
 *    and that ctx->active_cmd matches g_sk_opts[j].owner (unless global).
 *
 * 3. EXECUTION (PIPELINE):
 *    cli_execute() reads the bitmasks in ctx->active_cmd and ctx->active_opts
 *    to run the logic in a deterministic order.
 *
 * HANDLER RESPONSIBILITIES:
 * - Handlers must manually advance the index pointer (*i) to "consume" arguments.
 * - Flag handlers (no value) consume 1: (*i)++
 * - Value handlers (e.g. --path <p>) consume 2: (*i) += 2
 * - This allows handlers full control over the argument stream.
 */
