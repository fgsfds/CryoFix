#pragma once

// Detect manual edits to generated scripts before reapplying. SHA-256 of the
// unmodified original is checked separately against the Steam manifest.
static unsigned checksum(const char* p) {
    unsigned h = 2166136261u;
    while (*p) h = (h ^ (unsigned char)*p++) * 16777619u;
    return h;
}
static bool generated(const char* text) {
    unsigned expected;
    const char* body = strchr(text, '\n');
    return body && sscanf(text, "// CryoFix %x", &expected) == 1 && checksum(body+1) == expected;
}
static bool prepare(Script id, const Layout& layout, bool restore, bool safe) {
    auto& f = scripts[id];
    char hash[65]{};
    bool saved = GetFileAttributesW(f.backup) != INVALID_FILE_ATTRIBUTES;
    if (!fingerprint(f.path, hash) || (strcmp(hash, f.expected) &&
        (!saved || !f.read(f.path) || !generated(f.source)))) return false;
    const wchar_t* base = saved ? f.backup : f.path;
    if (!fingerprint(base, hash) || strcmp(hash, f.expected) || !f.read(base)) return false;
    if (restore || safe) {
        f.length = DWORD(strlen(f.source));
        memcpy(f.output, f.source, f.length);
    } else {
        if (!transform(id, layout)) return false;
        if (strcmp(f.output, f.source)) {
            char header[48];
            int n = snprintf(header, sizeof header, "// CryoFix %08x\r\n", checksum(f.output));
            if (f.length + n >= sizeof f.output) return false;
            memmove(f.output+n, f.output, f.length);
            memcpy(f.output, header, n);
            f.length += n;
        }
    }
    return true;
}

static int commitFiles(bool restore) {
    Config* files[Count+2] = {&video, &init};
    int count = 2;
    for (auto& script : scripts) files[count++] = &script;
    bool created[Count+2]{};
    int staged = 0;
    for (; staged < count; ++staged) {
        Config& f = *files[staged];
        if (!f.read(f.path)) break;
        if (!restore && GetFileAttributesW(f.backup) == INVALID_FILE_ATTRIBUTES) {
            if (!CopyFileW(f.path, f.backup, TRUE)) break;
            created[staged] = true;
        }
        if (!f.stage(f.output, f.length)) break;
    }
    int done = 0;
    if (staged == count) {
        for (; done < count; ++done) if (!files[done]->replace()) break;
        if (done == count) return 0;
    }
    fprintf(stderr, "Failed to update %ls\n", files[staged < count ? staged : done]->path);
    for (int i = done; i < staged; ++i) DeleteFileW(files[i]->temp);
    bool ok = true;
    while (done > 0) {
        Config& f = *files[--done];
        if (!f.stage(f.source, DWORD(strlen(f.source))) || !f.replace()) ok = false;
    }
    if (!ok) return fail("Rollback incomplete. Retain all .CryoFix.bak files for recovery.");
    for (int i = 0; i < count; ++i) if (created[i]) DeleteFileW(files[i]->backup);
    return fail("Changes rolled back.");
}
