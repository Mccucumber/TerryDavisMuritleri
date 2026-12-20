# 4. Kilitlenme (Deadlock) Tespit Yöntemi

## 4.1 Amaç ve kapsam

Kilitlenme, Coffman koşullarının (karşılıklı dışlama, tut ve bekle,
kesintisizlik, döngüsel bekleme) aynı anda sağlandığı durumda oluşur.
Tamponlar mutex ile korunduğu için ilk üç koşul sistemimizde zaten sağlanır;
belirleyici koşul döngüsel beklemedir. Modül kilitlenmeyi önlemek yerine
**tespit edip kullanıcıya göstermeyi** ve mümkünse **kurtarmayı** hedefler.
Yönergede istenen üç durum ayrı ayrı izlenir: **döngüsel bekleme** (Deney 3),
**bloke olmuş iş parçacıkları** ve **kaynak çekişmesi**. Ek olarak, kilit
tutulmadan yalnızca tamponların dolu olmasından doğan **kapasite kilitlenmesi**
de tespit edilir.

## 4.2 Bekleme grafiği modeli

Modül, isteğe bağlı özellik olarak önerilen **Bekleme Grafiği (Wait-for
Graph)** yaklaşımını kullanır. Düğümler iş parçacıklarıdır. Her iş parçacığı
için durumu (çalışıyor, kilit bekliyor, dolu/boş tampon bekliyor, sonlandı),
beklemeye başladığı an, tuttuğu kilitler ile girdi ve çıktı tamponları tutulur.
Kenarlar şöyle türetilir:

| Bekleme türü | Kenar | Model |
|---|---|---|
| T, R kilidini bekliyor ve kilit H'de | T → H | **VE**: yalnızca H bırakırsa T ilerler |
| T, X tamponu dolu olduğu için bekliyor | T → X'i tüketen herkes | **VEYA**: biri tüketirse yeter |
| T, X tamponu boş olduğu için bekliyor | T → X'e üreten herkes | **VEYA**: biri üretirse yeter |

Bu ayrım yanlış alarmı önler: boş A tamponunu bekleyen bir tüketici, A'ya
üreten iki üreticiden biri çalıştığı sürece kilitli sayılmamalıdır. Grafik,
iş parçacıklarının kilit isteme, alma ve bırakma ile tampon beklemesine
girme ve çıkma anlarında gönderdiği bildirimlerle güncellenir. Tampon modülü
bu bildirimleri kendiliğinden yapan hazır kilit ve bekleme fonksiyonlarını
kullanır; böylece bildirim unutulamaz. Bütün grafik tek bir modül kilidiyle
korunduğu için izleyici her kontrolde tutarlı bir anlık görüntüyle çalışır.

## 4.3 Tespit algoritması: grafik indirgeme

Ayrı bir **izleme iş parçacığı** grafiği 200 ms'de bir inceler ve kilitli
iş parçacıklarını **grafik indirgeme** ile bulur:

1. Çalışan, eşikten (1000 ms) kısa süredir bekleyen ya da sahibi olmayan bir
   kilidi bekleyen iş parçacıkları "ilerleyebilir" işaretlenir.
2. VE beklemesinde kilidin sahibi, VEYA beklemesinde adaylardan en az biri
   ilerleyebiliyorsa bekleyen iş parçacığı da ilerleyebilir sayılır. Bu adım
   hiçbir işaret değişmeyene kadar tekrarlanır.
3. Sonunda işaretlenmemiş kalan bekleyenler kilitlenmiş kümeyi oluşturur.

Klasik döngü aramasından farkı, VEYA beklemelerindeki basit döngüleri
kilitlenme saymamasıdır. 64 iş parçacığına kadar bir kontrolün maliyeti
milisaniyenin çok altındadır. Küme bulunduktan sonra içindeki kilit kenarları
izlenerek döngü çıkarılır ve "C1 -(B)-> C2 -(A)-> C1" biçiminde gösterilir:
C1, C2'deki B kilidini; C2 de C1'deki A kilidini beklemektedir. Kilit döngüsü
yoksa olay "kapasite kilitlenmesi" olarak sınıflandırılır.

**Eşik:** Tamponların dolup boşalması normaldir ve sinyal ile uyanma arasında
kısa gecikmeler olabilir. Eşik bu geçici durumların kilitlenme sanılmasını
önler. Gerçek kilitlenme kalıcı olduğundan eninde sonunda eşiği aşar ve
yakalanır. Eşik, en uzun çalışma periyodundan (100 ms) belirgin biçimde büyük
seçilmiştir.

**Tekrar sayım:** Bir olay yalnızca küme değiştiğinde ya da kümedeki bir iş
parçacığı son rapordan sonra beklemeye başladığında (kilitlenme çözülüp yeniden
oluştuğunda) yeni sayılır. Böylece çözülmeyen tek bir kilitlenme her kontrolde
yeniden sayılmaz ve **kilitlenme sıklığı** (olay/dakika) doğru ölçülür.

## 4.4 Kilitlenmeden kurtarma

Kilit döngüsü bulunduğunda bir **kurban** seçilir. Kurban beklemeyi bırakır,
tuttuğu kilitleri serbest bırakır ve kısa süre sonra yeniden dener; bu,
süreç geri almanın (rollback) iş parçacığı düzeyindeki karşılığıdır. Seçimde
şu kurallar uygulanır:

1. Yalnızca geri çekilebilir biçimde bekleyen iş parçacıkları aday olabilir.
   Aday yoksa kurtarma yapılmaz ve kullanıcıya bildirilir.
2. **Açlığı önlemek için** o ana kadar en az kez kurban seçilmiş aday tercih
   edilir.
3. Eşitlikte en az kilit tutan seçilir.

Kilitlenme başka yolla çözülürse kullanılmamış kurtarma istekleri temizlenir.
Kapasite kilitlenmesinde geri bırakılacak kilit olmadığından olay yalnızca
raporlanır; çözüm veri atmayı gerektirdiği için otomatik yapılmaz.

## 4.5 Bloke iş parçacıkları ve kaynak çekişmesi

Kilitli kümede olmadığı hâlde eşiğin üç katından uzun süre bekleyen iş
parçacıkları için **"uzun süredir bloke" uyarısı** verilir; bu, darboğaz veya
açlık belirtisidir. Her iş parçacığının bekleme sayısı ile toplam, ortalama ve
en uzun bloke süresi tutulup program sonunda tablo olarak basılır.

Her tampon kilidi için istek sayısı, çekişmeli (kilit başkasındayken yapılan)
istek oranı, ortalama bekleme süresi, aynı anda bekleyen en fazla iş parçacığı
sayısı ve tamponun kaç kez dolu/boş olduğu için beklemeye yol açtığı ölçülür.
İzleyici bu çekişme bilgisini 5 saniyede bir terminale yazar.

## 4.6 Kullanıcıya gösterilen çıktı

Tespit anında olay numarası, kilitlenmenin türü, **tespit gecikmesi**
(oluşumdan tespite geçen süre), her kilitli iş parçacığının neyi, ne
süredir ve kimi beklediği, döngü ve seçilen kurban yazılır. Deney 3'ten bir
örnek (kısaltılmış):

    [DL-MONITOR] !!! KILITLENME TESPIT EDILDI (#1) - 9 is parcacigi kalici olarak bloke
    [DL-MONITOR]     Tur: Dongusel bekleme (kilitler zit sirada alinmis)
    [DL-MONITOR]     Tespit gecikmesi: 1192 ms (kilitlenme olustuktan sonra)
    [DL-MONITOR]       C1: B kilidini bekliyor (1192 ms) -> sahibi C2
    [DL-MONITOR]       C2: A kilidini bekliyor (1192 ms) -> sahibi C1
    [DL-MONITOR]     Dongu: C1 -(B)-> C2 -(A)-> C1
    [DL-MONITOR]     Kurtarma: C1 kurban secildi, kilitlerini birakip yeniden denemesi istendi

İstenirse her olayın grafiği Graphviz dosyası olarak da yazılır; Şekil 4.1 ve
4.2 bu yolla çizilmiştir. Program sonundaki özet; kilitlenme sayısını ve
sıklığını, türlere göre dağılımı, kurtarma sayısını, ortalama ve en uzun tespit
gecikmesini, çekişme tablosunu ve iş parçacığı başına bloke sürelerini içerir.

![Şekil 4.1 – Zıt sıralı kilitlemede döngüsel bekleme](sekil_4_1_dongusel_bekleme.svg)

*Şekil 4.1 – Zıt sıralı kilitleme (Deney 3 modeli): C1, C2'deki B kilidini;
C2, C1'deki A kilidini bekler.*

![Şekil 4.2 – Kapasite kilitlenmesi](sekil_4_2_kapasite_kilitlenmesi.svg)

*Şekil 4.2 – Kapasite kilitlenmesi: iki tampon da dolu, her hibrit tüketici
diğerinin tüketmesini bekler.*

## 4.7 Doğrulama ve sonuçlar

Modül önce ayrı bir test programında beş senaryoyla (eşik 300 ms) sınanmıştır:
zıt sıralı kilitlemede döngü tespiti ve kurtarma, dolu tamponlarda kapasite
kilitlenmesi (bildirimlerle ve gerçek mutex/koşul değişkenleriyle), boş
tamponda bekleyen tüketici için yanlış alarm olmaması ve geri çekilemeyen
iş parçacıklarının kurban seçilmemesi. Tüm senaryolar tekrarlı çalıştırmalarda
geçmiş, tespit gecikmesi ortalama yaklaşık 385 ms ("eşik + bir kontrol
aralığı") olmuştur. 60 saniyelik deneylerin sonuçları aşağıdadır:

| Deney | Kilitlenme | Sıklık (/dk) | Tür | Ort. tespit gecikmesi | Kurtarma |
|---|---|---|---|---|---|
| Deney 3 – Kilitlenme | 50 | 49,8 | Döngüsel bekleme | 1.133,5 ms (1.122–1.193) | 50/50 |
| Deney 5 – Döngüsel bağımlılık | 0 | 0 | – | – | – |
| Deney 1, 2, 4 | 0 | 0 | – | – | – |

Deney 3'teki 50 olayın hepsinde aynı döngü (C1 → B → C2 → A → C1) bulunmuş;
iki tamponun kilidi de döngüde tutulduğundan 9 iş parçacığının tamamı bloke
raporlanmıştır. C1 ve C2 25'er kez kurban seçilmiş, yani kurbanlık adil
dağılmıştır. Deney 5'te tamponlar hiç dolmadığından kilitlenme oluşmamış ve
yanlış alarm verilmemiştir; ancak B'yi bekleyen C5–C8 için "uzun süredir bloke"
uyarısı verilmiştir. Bu iş parçacıkları 60 saniye boyunca öğe alamamıştır;
üreticiler çalışmaya devam ettiği için bu bir kilitlenme değil açlıktır
(bkz. Bölüm 6.5). Kontrol deneylerinde de yanlış alarm görülmemiştir.

## 4.8 Sınırlamalar

- Tespit bildirimlere dayanır; izleme modülüne bildirilmeden alınan bir
  kilitten doğan kilitlenme görülemez.
- Eşikten kısa süren kilitlenmeler tanım gereği raporlanmaz ve tespit en az
  eşik kadar gecikir; Deney 3'te bu, çalışma süresinin büyük kısmının kilitli
  geçmesine yol açmıştır.
- Kapasite kilitlenmelerinde otomatik kurtarma yapılmaz.
