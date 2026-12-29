/*
 * SDL_getenv / SDL_setenv for AAR: a private environment, on every platform.
 *
 * Replaces upstream src/stdlib/SDL_getenv.c (the build excludes it). Upstream
 * reads the process environment on Windows even without HAVE_GETENV, and on
 * a Windows host runner that environment holds SDL_VIDEODRIVER and
 * SDL_AUDIODRIVER=dummy, set by the runner for its own SDL. This SDL must
 * not follow them, so it keeps its own store, as upstream does on platforms
 * without an environment. On the Amiga there is no process environment for
 * SDL to read anyway.
 *
 * The code is upstream's "roll our own" variant.
 */
#include "SDL_internal.h"
#include "SDL_stdinc.h"

static char **SDL_env = (char **)0;

int SDL_setenv(const char *name, const char *value, int overwrite)
{
    int added;
    size_t len, i;
    char **new_env;
    char *new_variable;

    if (!name || *name == '\0' || SDL_strchr(name, '=') != NULL || !value) {
        return -1;
    }
    if (!overwrite && SDL_getenv(name)) {
        return 0;
    }

    len = SDL_strlen(name) + SDL_strlen(value) + 2;
    new_variable = (char *)SDL_malloc(len);
    if (!new_variable) {
        return -1;
    }
    SDL_snprintf(new_variable, len, "%s=%s", name, value);
    value = new_variable + SDL_strlen(name) + 1;
    name = new_variable;

    added = 0;
    i = 0;
    if (SDL_env) {
        len = (value - name);
        for (; SDL_env[i]; ++i) {
            if (SDL_strncmp(SDL_env[i], name, len) == 0) {
                break;
            }
        }
        if (SDL_env[i]) {
            SDL_free(SDL_env[i]);
            SDL_env[i] = new_variable;
            added = 1;
        }
    }
    if (!added) {
        new_env = (char **)SDL_realloc(SDL_env, (i + 2) * sizeof(char *));
        if (new_env) {
            SDL_env = new_env;
            SDL_env[i++] = new_variable;
            SDL_env[i++] = (char *)0;
            added = 1;
        } else {
            SDL_free(new_variable);
        }
    }
    return added ? 0 : -1;
}

char *SDL_getenv(const char *name)
{
    size_t len, i;
    char *value = (char *)0;

    if (!name || *name == '\0') {
        return NULL;
    }
    if (SDL_env) {
        len = SDL_strlen(name);
        for (i = 0; SDL_env[i] && !value; ++i) {
            if ((SDL_strncmp(SDL_env[i], name, len) == 0) && (SDL_env[i][len] == '=')) {
                value = &SDL_env[i][len + 1];
            }
        }
    }
    return value;
}
