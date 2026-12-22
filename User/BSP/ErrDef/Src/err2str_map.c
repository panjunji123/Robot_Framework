#include <errdef.h>
#include <err2str.h>
#include <stddef.h>

const char* _err2str_map[]={
    "NO Error",
    "Unknown Error",
    "Timeout",
    "False Parameter",
    "Device Busy",
    "Low Layer API Error"
};

const int _err2str_map_len=sizeof(_err2str_map)/sizeof(const char* );

const char* err2str(error_t errorcode)
{
    if(errorcode<0) return NULL;
    if(errorcode<_err2str_map_len)
    {
        return _err2str_map[(int)errorcode];
    }
    return NULL;
}