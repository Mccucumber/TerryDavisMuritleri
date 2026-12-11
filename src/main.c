#include <stdio.h>
#include "common/buffer.h"
#include "common/parser.h"
#include "common/deadlock.h"
#include "common/utils.h"

/* Ana program giris noktasi - Is Grubu 1 tarafindan doldurulacak */
int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Kullanim: %s <yapilandirma_dosyasi>\n", argv[0]);
        return 1;
    }
    log_event("MAIN", "Sistem baslatiliyor: %s", argv[1]);
    return 0;
}
