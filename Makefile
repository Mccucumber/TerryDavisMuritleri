# ==============================================================================
# TerryDavisMuritleri - Uretici/Tuketici Simulasyonu Makefile
# ------------------------------------------------------------------------------
# Kullanim:
#   make          -> projeyi derler, kok dizinde 'sim_app' calistirilabilir
#                    dosyasini uretir
#   make clean    -> derleme ciktilarini (.o, .d ve sim_app) siler
#   make run      -> configs/ornek.cfg ile programi calistirir
#   make run CFG=configs/deney1.cfg -> istenen yapilandirma ile calistirir
#
# NOT: Komut (recipe) satirlari BOSLUK ile degil TAB karakteri ile baslamalidir,
#      aksi halde make "missing separator" hatasi verir.
# ==============================================================================

# Derleyici ve derleme bayraklari
#   -Wall -Wextra : tum onemli uyarilari acar (hedef: sifir uyari)
#   -g            : hata ayiklama (gdb) bilgisi ekler
#   -pthread      : POSIX is parcacigi kutuphanesini derleme ve baglamaya ekler
#   -Isrc/common  : ortak baslik dosyalarinin arama yolu
#   -MMD -MP      : her .c icin .d bagimlilik dosyasi uretir; boylece bir .h
#                   degistiginde onu kullanan .c dosyalari da yeniden derlenir
CC      = gcc
CFLAGS  = -Wall -Wextra -g -pthread -Isrc/common -MMD -MP
LDFLAGS = -pthread

# Kaynak dosyalari: src/ ve src/common/ altindaki tum .c dosyalari otomatik
# bulunur; yeni bir .c eklendiginde Makefile'i degistirmeye gerek kalmaz.
SRCS = $(wildcard src/*.c) $(wildcard src/common/*.c)
OBJS = $(SRCS:.c=.o)
DEPS = $(OBJS:.o=.d)

# Uretilecek calistirilabilir dosya ve varsayilan yapilandirma dosyasi
TARGET = sim_app
CFG   ?= configs/ornek.cfg

# Varsayilan hedef: 'make' yazildiginda calisir
all: $(TARGET)

# Nesne dosyalarini baglayarak calistirilabilir dosyayi olusturur
$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

# Her .c dosyasini ayni klasorde bir .o dosyasina derler
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Programi secilen yapilandirma dosyasi ile calistirir
run: $(TARGET)
	./$(TARGET) $(CFG)

# Derleme ciktilarini temizler
clean:
	rm -f $(OBJS) $(DEPS) $(TARGET) $(TARGET).exe

# Otomatik uretilen bagimlilik dosyalarini dahil et (ilk derlemede yoklar)
-include $(DEPS)

.PHONY: all run clean
