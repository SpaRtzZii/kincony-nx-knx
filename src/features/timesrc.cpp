// Heure locale : aucune, objet KNX date/heure (DPT 19.001) ou serveur NTP choisi par l'utilisateur.
#include "timesrc.h"
#include <sys/time.h>
#include "../config.h"
#include "../settings.h"

namespace timesrc
{
    void begin()
    {
        setenv("TZ", LOCAL_TZ, 1);
        tzset();
        if (cfg.timeSource == 2 && cfg.ntpServer[0])
            configTzTime(LOCAL_TZ, cfg.ntpServer);
    }

    void setLocal(const struct tm& t)
    {
        struct tm copy = t;
        copy.tm_isdst = -1;
        time_t epoch = mktime(&copy);     // interprété dans le fuseau LOCAL_TZ
        if (epoch <= 0)
            return;
        struct timeval tv = {epoch, 0};
        settimeofday(&tv, nullptr);
    }

    bool valid() { return time(nullptr) > 1700000000; }

    String now(const char* fmt)
    {
        if (!valid())
            return String();
        time_t t = time(nullptr);
        struct tm lt;
        localtime_r(&t, &lt);
        char buf[40];
        strftime(buf, sizeof buf, fmt, &lt);
        return String(buf);
    }
}
