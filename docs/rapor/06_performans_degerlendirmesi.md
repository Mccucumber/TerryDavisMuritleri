# 6. Performans Değerlendirmesi

## 6.1 Genel sonuçlar

| Deney | Verim (öğe/sn) | Ort. kilit bekleme (ms) | Ort. bloke (ms) | En uzun bloke (ms) | CPU (%) | Kilitlenme (/dk) |
|---|---|---|---|---|---|---|
| 1 – Düşük yük | 195,5 | 0,04 | 0,10 | 10 | 2,4 | 0 |
| 2 – Yüksek yük | 979,3 | 0,06 | 0,16 | 10 | 9,3 | 0 |
| 3 – Kilitlenme | 11,0 | 285,5 | 212,6 | 1.200 | 1,0 | 49,8 |
| 4 – Darboğaz | 79,5 | 0,03 | 115,3 | 791 | 1,4 | 0 |
| 5 – Döngüsel bağımlılık | 59,8 | 0,01 | 156,6 | 59.999 | 1,0 | 0 |

*Tablo 6.1 – 60 saniyelik deneylerin sonuçları*

![Şekil 6.1 – Deneylere göre verim](sekil_6_1_verim.png)

*Şekil 6.1 – Deneylere göre verim*

![Şekil 6.2 – Bloke geçen sürenin payı](sekil_6_2_bloke_sure.png)

*Şekil 6.2 – İş parçacıklarının bloke geçirdiği sürenin payı. Hem kilit hem de
tampon dolu/boş beklemeleri dahildir.*

## 6.2 Yük artışının etkisi (Deney 1 ve 2)

Deney 1'de iki üretici saniyede en fazla 200, Deney 2'de on üretici en fazla
1.000 öğe üretebilir. Ölçülen verim her iki deneyde de bu sınırın yaklaşık
%98'idir. İş parçacığı sayısı 5 katına çıktığında verim de 5 katına çıkmıştır.
Yani sistem bu yük aralığında doğrusal ölçeklenmiştir.

İstek anında kilidin başkasında olma oranı iki deneyde de yaklaşık %27'dir.
Buna rağmen ortalama kilit bekleme süresi 0,1 ms'nin altında kalmıştır. Bunun
nedeni kritik bölgenin kısa olmasıdır: iş parçacıkları zamanlarının çoğunu kilit
tutmadan, uyuyarak geçirir. Aynı anda kilit bekleyen en fazla iş parçacığı sayısı
ise 3'ten 18'e çıkmıştır. Çok daha yüksek yüklerde ilk zorlanacak yerin bu tek
kilit olması beklenir.

## 6.3 Kilitlenmenin maliyeti (Deney 3)

60 saniyede 50 kilitlenme oluşmuş, hepsi tespit edilmiş ve kurban seçilerek
çözülmüştür. Verim ise saniyede 11 öğeye düşmüştür. Bir kilitlenmenin tespiti
ortalama 1.133,5 ms sürdüğü için sistem, çalışma süresinin yaklaşık %94'ünü
kilitli geçirmiştir. C1 ve C2 iki tamponun da kilidini tuttuğundan yalnızca
kendileri değil, bütün iş parçacıkları durmuştur. Şekil 6.2'de üreticilerin ve
tüketicilerin sürenin %95'inden fazlasında bloke görünmesi bunu doğrular.

Tespit gecikmesinin büyük bölümü 1 saniyelik eşikten gelir. Eşik kısaltılırsa
sistem daha çabuk kurtulur, ancak uzun süren normal beklemelerin kilitlenme
sanılma riski artar. Kalıcı çözüm kilitlenmeyi baştan önlemektir: bütün iş
parçacıkları kilitleri aynı sırada isteseydi döngüsel bekleme oluşmazdı.

## 6.4 Darboğaz (Deney 4)

Dört üretici saniyede en fazla 80 öğe üretebilirken on tüketici 1.000 öğe
işleyebilir. Ölçülen 79,5 değeri, verimi üreticilerin belirlediğini gösterir.
Tüketiciler sürenin %91,8'inde boş tamponu beklemiş, üreticiler ise neredeyse
hiç beklememiştir. Bu durumda tüketici eklemek ya da tamponu büyütmek verimi
artırmaz; üretim hızının artırılması gerekir.

## 6.5 Döngüsel bağımlılık ve açlık (Deney 5)

A → B → A döngüsüne rağmen kilitlenme oluşmamıştır. C9 ve C10, A'dan aldığı
öğeleri sistemden çıkardığı ve üreticiler yavaş olduğu için tamponlar hiç
dolmamıştır. Üreticilerin ürettiği 1.196 öğeye karşılık C9 ve C10 da toplam 1.196
öğe tüketmiştir. Tablodaki 59,8 değeri ara aktarımları da içerir; sistemden
çıkan öğeye göre gerçek verim saniyede yaklaşık 20'dir.

Buna karşılık bir **açlık (starvation)** durumu görülmüştür. B tamponunu bekleyen
altı hibritten yalnızca C3 ve C4 çalışmış, C5–C8 60 saniye boyunca hiç öğe alamamıştır.

![Şekil 6.3 – Deney 5'te hibritlerin iş paylaşımı](sekil_6_3_deney5_aclik.png)

*Şekil 6.3 – Deney 5'te B tamponunu bekleyen hibritlerin aldığı öğe sayısı*

Bunun iki nedeni vardır. Birincisi, B'ye saniyede yalnızca 20 öğe gelir ve bu iş
için iki hibrit yeterlidir. İkincisi, koşul değişkenine gönderilen sinyal
bekleyenlerden birini uyandırır, ancak hangisinin uyanacağı konusunda adil bir
sıra garanti etmez. Açlık burada verimi düşürmemiştir, fakat işin eşit dağılması
gereken bir sistemde sorun olur.
