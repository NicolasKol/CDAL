/* Minimal stub mimicking an outdated cdal.dll missing newer exports. */
__declspec(dllexport) const char* cdal_library_version(void) {
    return "0.1.0";
}
