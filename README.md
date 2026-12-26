# TerryDavisMuritleri

**Çoklu İş Parçacıklı Üretici–Tüketici Sistemi ve Kilitlenme Tespiti**

Sakarya Üniversitesi Bilgisayar Mühendisliği, İşletim Sistemleri dersi 2026–2027 Güz dönemi projesi (Grup 26).

**Repo:** https://github.com/Mccucumber/TerryDavisMuritleri

## Geliştiriciler

| Geliştirici | GitHub | Sorumluluk |
|---|---|---|
| Ufuk Berk Bayraktar | [@Mccucumber](https://github.com/Mccucumber) | Makefile, ana program (`main.c`), sınırlı tampon (`buffer`), loglama ve metrikler (`utils`), rapor 3. bölüm (Senkronizasyon Tasarımı) |
| Recep Öztürk | [@rcpztrrk](https://github.com/rcpztrrk) | Yapılandırma ayrıştırıcısı (`parser`), üretici, tüketici ve hibrit iş parçacıkları (`producer`, `consumer`, `worker`), deney yapılandırmaları, rapor 2., 5., 6. ve 7. bölümler |
| Burak Kahveci | [@TheJeynn](https://github.com/TheJeynn) | Kilitlenme tespit modülü (`deadlock`), testler (`tests/`), rapor kapağı, 1. ve 4. bölümler |

## Proje Hakkında

C dili ve POSIX iş parçacıkları (pthread) ile yazılmış, A ve B adlı iki sınırlı tampon üzerinde çalışan bir üretici–tüketici sistemidir.

- **Üreticiler** belirli aralıklarla tamsayı üretip tampona yazar.
- **Tüketiciler** tampondan öğe alıp belirli bir süre işler.
- **Hibrit tüketiciler** bir tampondan aldığı öğeyi diğer tampona aktarır.
- Tamponlar **mutex** ve **koşul değişkenleriyle** korunur; çalışma bayrağı `atomic_bool`'dur.
- Ayrı bir **izleme iş parçacığı**, bekleme grafiği (wait-for graph) üzerinde grafik indirgeme yaparak döngüsel beklemeyi, kapasite kilitlenmesini, uzun süre bloke kalan iş parçacıklarını ve kaynak çekişmesini tespit eder. Kilit döngüsünde bir kurban seçerek kilitlenmeyi çözer.
- Program sonunda verim, kilit bekleme ve bloke süreleri, CPU kullanımı ve kilitlenme özeti yazdırılır.

## Dizin Yapısı

```
.
├── Makefile
├── configs/            Yapılandırma dosyaları (ornek.cfg, deney1–5.cfg)
├── src/
│   ├── main.c          Ana program: yapılandırmayı okur, iş parçacıklarını başlatır ve bekler
│   ├── producer.c      Üretici iş parçacığı
│   ├── consumer.c      Tüketici ve hibrit tüketici iş parçacığı
│   └── common/
│       ├── buffer.*    Sınırlı (dairesel) tampon
│       ├── parser.*    Yapılandırma dosyası ayrıştırıcısı
│       ├── worker.*    Üretici ve tüketicilerin ortak yardımcıları
│       ├── deadlock.*  Kilitlenme tespit ve kurtarma modülü
│       └── utils.*     Loglama, zaman ve performans metrikleri
├── tests/
│   └── test_deadlock.c Kilitlenme modülü testleri
└── docs/
    ├── rapor.docx      Teknik rapor (Word)
    ├── rapor/          Rapordaki şekillerin kaynak dosyaları
    └── ciktilar/       60 saniyelik 5 deneyin terminal çıktıları
```

## Derleme ve Çalıştırma

Linux (veya WSL / Docker) üzerinde GCC ve `make` gerekir. Proje `sys/resource.h` kullandığı için doğrudan Windows'ta (MinGW) derlenmez.

```sh
make                                  # sim_app dosyasını üretir
make run                              # configs/ornek.cfg ile çalıştırır
make run CFG=configs/deney3.cfg       # istenen yapılandırmayla çalıştırır
./sim_app configs/deney1.cfg          # doğrudan çalıştırma
make clean                            # derleme çıktılarını siler
```

Ekrana performans ve kilitlenme özetleri, ilk kilitlenme olayının ayrıntısı ve varsa hatalar basılır. Tüm loglar, sonunda özetle birlikte, `docs/ciktilar/<yapılandırma adı>_<tarih_saat>.log` dosyasına yazılır.

Tüm logları ekranda görmek için:

```sh
./sim_app --verbose configs/deney1.cfg
```

## Yapılandırma Dosyası

Satırların sırası önemli değildir. `//` ile başlayan kısımlar yorumdur.

| Satır | Anlamı |
|---|---|
| `A[22]` | A tamponunun kapasitesi 22 öğe |
| `t:60` | Çalışma süresi (saniye) |
| `P1>A` | P1 üreticisi A tamponuna yazar |
| `A>C1` | C1 tüketicisi A tamponundan okur |
| `B>C3>A` | C3 hibrit tüketicisi B'den okuyup A'ya yazar |
| `P1:10` | P1'in üretim periyodu (ms); tüketicilerde işleme süresi |
| `mode:deadlock` | Hibritler iki kilidi iç içe alır (yalnızca Deney 3 için) |

Örnek (`configs/ornek.cfg`):

```
A[22]
B[12]
t:20
P1>A
P2>A
P3>B
A>C1
B>C2
B>C3>A
P1:2
P2:3
P3:2
C1:2
C2:3
C3:2
```

## Deneyler

| Deney | Yapılandırma | Amaç |
|---|---|---|
| 1 – Düşük yük | `configs/deney1.cfg` | 2 üretici, 2 tüketici, tek tampon |
| 2 – Yüksek yük | `configs/deney2.cfg` | 10 üretici, 10 tüketici, tek tampon |
| 3 – Kilitlenme | `configs/deney3.cfg` | Zıt sıralı kilitleme ile döngüsel bekleme |
| 4 – Darboğaz | `configs/deney4.cfg` | Yavaş üreticiler, hızlı tüketiciler |
| 5 – Döngüsel bağımlılık | `configs/deney5.cfg` | A → B → A veri döngüsü |

Her deney 60 saniye sürer. Terminal çıktıları `docs/ciktilar/` klasöründedir; sonuçların değerlendirmesi raporun 5. ve 6. bölümlerindedir.

## Testler

Kilitlenme modülünün testleri (proje kök dizininde):

```sh
gcc -Wall -Wextra -pthread -Isrc/common tests/test_deadlock.c \
    src/common/deadlock.c src/common/utils.c -o test_deadlock
./test_deadlock
```

Bütün testler geçerse program `TUM TESTLER GECTI` yazar ve 0 koduyla çıkar.

## Rapor

Teknik rapor `docs/rapor.docx` dosyasındadır. Teslim edilecek PDF, Word'de *Dosya → Farklı Kaydet → PDF* ile `docs/REPORT.pdf` olarak oluşturulur.
