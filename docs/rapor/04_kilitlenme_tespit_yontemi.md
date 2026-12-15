# 4. Kilitlenme (Deadlock) Tespit Yöntemi

> Hazırlayan: İş Grubu 3 (Burak Kahveci)
> Not: Bu bölüm rapora kaynak kodu içermeden eklenmek üzere hazırlanmıştır.
> Deney 3 ve Deney 5'in 60 saniyelik ölçüm sonuçları, deneyler çalıştırıldıktan
> sonra 4.8 numaralı alt bölümdeki tabloya işlenecektir.

## 4.1 Amaç ve kapsam

Kilitlenme, bir grup iş parçacığının her birinin, yine aynı gruptaki başka bir
iş parçacığının elinde tuttuğu kaynağı beklemesi ve bu yüzden hiçbirinin ilerleyememesi
durumudur. Coffman ve arkadaşlarının tanımladığı dört koşul (karşılıklı dışlama,
tut ve bekle, kesintisizlik ve döngüsel bekleme) aynı anda sağlandığında
kilitlenme oluşur. Projemizde ilk üç koşul, sınırlı tamponların mutex ile
korunması nedeniyle doğal olarak sağlanmaktadır. Dolayısıyla kilitlenmenin
oluşup oluşmadığını belirleyen asıl koşul döngüsel beklemedir.

Tasarladığımız modül, kilitlenmeyi önlemek yerine **tespit edip kullanıcıya
göstermeyi** ve mümkün olduğunda **kurtarmayı** hedefler. Proje yönergesinde
istenen üç durum ayrı ayrı izlenir:

1. **Döngüsel bekleme (circular wait):** İş parçacıklarının kilitleri zıt sırada
   alması sonucu oluşan döngüler (Deney 3).
2. **Bloke olmuş iş parçacıkları:** Uzun süredir ilerleyemeyen iş parçacıkları.
3. **Kaynak çekişmesi (resource contention):** Her tamponun kilidi için yapılan
   isteklerin ne kadarının beklemeye yol açtığı.

Bunlara ek olarak, mutex kullanılmadan yalnızca tamponların dolu ya da boş
olması nedeniyle oluşan ve Deney 5'te ortaya çıkabilen **kapasite
kilitlenmesi** de tespit edilmektedir.

## 4.2 Bekleme grafiği modeli

Modül, isteğe bağlı özellik olarak önerilen **Bekleme Grafiği (Wait-for Graph)**
yaklaşımını kullanır. Grafiğin düğümleri üretici, tüketici ve hibrit iş
parçacıklarıdır (P1, C1, C3 gibi). Her iş parçacığı için modül şu bilgileri tutar:

- O anki durumu: çalışıyor, bir kilidi bekliyor, tampon dolu olduğu için
  bekliyor, tampon boş olduğu için bekliyor ya da sonlandı.
- Beklemeye başladığı an.
- Hangi tamponların kilidini elinde tuttuğu.
- Hangi tampondan tükettiği ve hangi tampona ürettiği (yapılandırma
  dosyasındaki bağlantılardan gelir; örneğin "B>C3>A" için girişi B, çıkışı A).

Her kaynak (A ve B tamponlarının kilitleri) için de kilidin o anda hangi iş
parçacığında olduğu tutulur. Bu bilgilerden iki tür kenar türetilir:

| Bekleme türü | Kenar | Model |
|---|---|---|
| T, R kilidini bekliyor ve kilit H'de | T → H | **VE** (yalnızca H bırakırsa T ilerler) |
| T, X tamponu dolu olduğu için yer bekliyor | T → X'i tüketen herkes | **VEYA** (herhangi biri tüketirse T ilerler) |
| T, X tamponu boş olduğu için veri bekliyor | T → X'e üreten herkes | **VEYA** (herhangi biri üretirse T ilerler) |

Bu ayrım önemlidir. Kilit beklemesinde bir iş parçacığı tek bir sahibe
bağlıdır. Tampon beklemesinde ise birden çok iş parçacığından herhangi biri onu
kurtarabilir. Bu yüzden VEYA kenarlarında grafikte basit bir döngü bulunması
kilitlenme anlamına gelmez. Örneğin boş A tamponunu bekleyen bir tüketici,
A'ya üreten iki üreticiden biri çalıştığı sürece kilitli sayılmamalıdır.

Grafik, iş parçacıklarının çalışma sırasında gönderdiği bildirimlerle güncellenir:
kilidi istemeden hemen önce, kilidi aldıktan hemen sonra, kilidi bırakmadan
hemen önce, tampon dolu/boş beklemesine girerken ve bu beklemeden çıkarken.
Ortak entegrasyon hatalarını önlemek için bu bildirimleri kendiliğinden yapan
hazır kilit alma, kilit bırakma ve koşul değişkeninde bekleme fonksiyonları
sağlanmıştır. Tampon modülü pthread fonksiyonları yerine bunları çağırarak
izleme modülüyle hiçbir ek kod yazmadan bütünleşir. Bütün grafik verisi tek
bir modül kilidiyle korunur; bu nedenle izleyici her kontrolde tutarlı bir
anlık görüntü üzerinde çalışır.

## 4.3 Tespit algoritması: grafik indirgeme

Arka planda bağımsız çalışan bir **izleme iş parçacığı**, grafiği periyodik
olarak (varsayılan 200 ms'de bir) inceler. Kilitlenmiş iş parçacıkları
**grafik indirgeme (graph reduction)** yöntemiyle bulunur:

1. **Başlangıç:** Çalışan ya da uyuyan (sleep) her iş parçacığı "ilerleyebilir"
   olarak işaretlenir. Belirlenen eşik süresinden (varsayılan 1000 ms) daha
   kısa süredir bekleyenler de ilerleyebilir sayılır. Beklediği kilit o anda
   kimsede değilse iş parçacığı birazdan kilidi alacağı için o da ilerleyebilir
   kabul edilir.
2. **Yayılım:** Bekleyen bir iş parçacığı için, VE beklemesinde kilidin sahibi,
   VEYA beklemesinde ise adaylardan en az biri ilerleyebilir durumdaysa o iş
   parçacığı da ilerleyebilir olarak işaretlenir. Bu adım, hiçbir işaret
   değişmeyene kadar tekrarlanır.
3. **Sonuç:** Bu işlemin sonunda hâlâ ilerleyebilir işaretlenmemiş bekleyen iş
   parçacıkları, birbirini sonsuza kadar bekleyen kümeyi, yani kilitlenmeyi
   oluşturur.

Bu yöntem, işletim sistemleri literatüründeki kaynak tahsis grafiği
indirgemesinin VE/VEYA beklemelerini birlikte destekleyen bir uyarlamasıdır.
Klasik döngü aramasından farkı şudur: VEYA beklemelerinde basit bir döngü
kilitlenme için yeterli değildir. İndirgeme bu durumu doğru ele alır ve yanlış
alarm üretmez. En fazla 64 iş parçacığı için her kontrolün maliyeti
milisaniyenin çok altındadır ve sistemin verimine ölçülebilir bir etkisi yoktur.

**Döngünün gösterilmesi:** Kilitlenmiş küme bulunduktan sonra, küme içindeki
kilit kenarları izlenir. Her iş parçacığı en fazla bir kilidi beklediği için bu
kenarlar basit bir zincir oluşturur. Zincirde daha önce ziyaret edilmiş bir
düğüme dönüldüğünde döngü bulunmuş olur ve kullanıcıya
"C1 -(B)-> C2 -(A)-> C1" biçiminde gösterilir. Bu gösterim şöyle okunur: C1, C2'nin
elindeki B kilidini; C2 de C1'in elindeki A kilidini beklemektedir. Kümede kilit
döngüsü yoksa kilitlenme "kapasite kilitlenmesi" olarak sınıflandırılır.

**Eşik süresinin gerekçesi:** Tamponların dolması ve boşalması normal
çalışmanın bir parçasıdır. Ayrıca bildirimlerle gerçek durum arasında çok kısa
gecikmeler olabilir; örneğin bir sinyal gönderilmiş ama bekleyen iş parçacığı
henüz uyanmamış olabilir. Eşik, bu geçici durumların kilitlenme sanılmasını
önler. Gerçek bir kilitlenme kalıcı olduğundan, kümedeki tüm iş parçacıkları
eninde sonunda eşiği aşar ve yakalanır. Eşik, çalışma periyotlarının en uzunundan
(Deney 5'te 100 ms) belirgin biçimde büyük seçilmelidir.

## 4.4 Aynı olayın tekrar sayılmaması

İzleyici her kontrolde kilitlenmiş kümeyi yeniden hesaplar. Bir olay yalnızca
şu iki durumda **yeni kilitlenme** olarak sayılır ve raporlanır:

- Küme bir önceki kontroldeki kümeden farklıysa,
- veya kümedeki bir iş parçacığı beklemeye son rapordan **sonra** başlamışsa,
  yani kilitlenme çözülüp aynı iş parçacıkları arasında yeniden oluşmuşsa.

Böylece hiç çözülmeyen tek bir kilitlenme saniyede beş kez sayılmaz. Buna
karşılık sık sık oluşup çözülen kilitlenmelerin her biri ayrı bir olay olarak
sayılır. Raporda istenen **kilitlenme sıklığı** metriği (dakikadaki olay sayısı)
bu sayımdan elde edilir.

## 4.5 Kilitlenmeden kurtarma

Bir kilit döngüsü tespit edildiğinde döngüyü kırmak için bir **kurban (victim)**
seçilir. Kurbana beklemeyi bırakması, elindeki kilitleri serbest bırakması ve
kısa bir süre sonra yeniden denemesi bildirilir. Bu, literatürdeki "bir
süreci geri alma (rollback)" kurtarma yönteminin iş parçacığı düzeyindeki
karşılığıdır. Kurban seçiminde üç kural uygulanır:

1. Yalnızca beklemesi kurtarmayı destekleyen (kilidi geri çekilebilir biçimde
   bekleyen) iş parçacıkları aday olabilir. Hiçbiri desteklemiyorsa kurtarma
   yapılmaz ve bu durum kullanıcıya bildirilir.
2. **Açlığı (starvation) önlemek için** adaylar arasından o ana kadar en az kez
   kurban seçilmiş olan tercih edilir. Böylece kurbanlık sırayla dağılır ve
   hiçbir iş parçacığı sürekli geri çekilmek zorunda kalmaz.
3. Eşitlik durumunda en az kilit tutan iş parçacığı seçilir; böylece geri
   alınan iş en aza iner.

Kilitlenme başka bir yolla çözülürse, kurbana gönderilmiş ama henüz
kullanılmamış istekler temizlenir. Böylece ilgisiz bir anda gereksiz bir geri
çekilme yaşanmaz.

Kapasite kilitlenmelerinde (Deney 5) kilit tutulmadığı için geri çekilecek bir
kilit yoktur. Bu tür olaylar tespit edilip raporlanır, ancak otomatik kurtarma
yapılmaz. Döngüyü kırmanın tek yolu bir iş parçacığının elindeki veriyi
atmasıdır; bu da veri kaybı anlamına geldiğinden kullanıcının kararına bırakılmıştır.

## 4.6 Bloke iş parçacıkları ve kaynak çekişmesinin izlenmesi

**Bloke iş parçacıkları:** Kilitlenmiş kümede olmadığı halde eşiğin üç katından
uzun süredir bekleyen iş parçacıkları için ayrıca uyarı verilir. Bu, kilitlenme
olmasa bile sistemde bir darboğaz olduğunu gösterir (Deney 4'te üreticilerin
yavaş kalması gibi). Her iş parçacığı için toplam bekleme sayısı, toplam,
ortalama ve en uzun bloke süreleri tutulur. Bunlar program sonunda tablo
halinde raporlanır ve doğrudan "iş parçacığı bloke olma süreleri" metriğini
verir.

**Kaynak çekişmesi:** Her tampon kilidi için toplam istek sayısı, başarılı kilit
alma sayısı, kilidin başkasında olduğu sırada yapılan (çekişmeli) istek sayısı,
ortalama bekleme süresi ve aynı anda bekleyen en fazla iş parçacığı sayısı
ölçülür. İzleyici her 5 saniyede bir son pencereye ait çekişme oranını ve
ortalama beklemeyi kullanıcıya gösterir. Ayrıca tamponun kaç kez "dolu" ve kaç
kez "boş" olduğu için beklemeye neden olduğu da sayılır.

## 4.7 Kullanıcıya gösterilen çıktılar

Bir kilitlenme tespit edildiğinde terminale aşağıdakiler yazılır:

- Olayın sıra numarası ve kilitli iş parçacığı sayısı,
- Kilitlenmenin türü (döngüsel bekleme ya da kapasite kilitlenmesi),
- **Tespit gecikmesi**, yani kilitlenmenin oluştuğu andan tespit edildiği ana
  kadar geçen süre,
- Kilitli her iş parçacığının neyi beklediği, ne kadar süredir beklediği ve
  kimi beklediği,
- Varsa döngünün kendisi ve kurtarma için seçilen kurban.

Örnek çıktı (test programından):

    [DL-MONITOR] !!! KILITLENME TESPIT EDILDI (#1) - 2 is parcacigi kalici olarak bloke
    [DL-MONITOR]     Tur: Dongusel bekleme (kilitler zit sirada alinmis)
    [DL-MONITOR]     Tespit gecikmesi: 341 ms (kilitlenme olustuktan sonra)
    [DL-MONITOR]     Bekleme grafigi:
    [DL-MONITOR]       C1: B kilidini bekliyor (342 ms) -> sahibi C2
    [DL-MONITOR]       C2: A kilidini bekliyor (342 ms) -> sahibi C1
    [DL-MONITOR]     Dongu: C1 -(B)-> C2 -(A)-> C1
    [DL-MONITOR]     Kurtarma: C1 kurban secildi, kilitlerini birakip yeniden denemesi istendi

İstenirse her olayın bekleme grafiği ayrıca Graphviz biçiminde bir dosyaya
yazılır. Bu dosyadan rapordaki şekiller üretilebilir: kilitli iş parçacıkları
kırmızı, kilit kenarları düz, tampon kenarları kesikli ve döngü kenarları kalın
kırmızı gösterilir. Şekil 4.1 ve Şekil 4.2 bu yöntemle elde edilen iki örneği
göstermektedir.

![Şekil 4.1 – Zıt sıralı kilitlemede döngüsel bekleme](sekil_4_1_dongusel_bekleme.svg)

*Şekil 4.1 – Zıt sıralı kilitleme (Deney 3 modeli): C1, C2'deki B kilidini;
C2, C1'deki A kilidini bekler.*

![Şekil 4.2 – Kapasite kilitlenmesi](sekil_4_2_kapasite_kilitlenmesi.svg)

*Şekil 4.2 – Kapasite kilitlenmesi (Deney 5 modeli): İki tampon da dolu; her
hibrit tüketici, diğerinin tüketmesini bekler.*

Program sonunda verilen özet; toplam kilitlenme sayısını, dakikadaki
kilitlenme sıklığını, türlere göre dağılımı, kurtarma sayısını, ortalama ve en
uzun tespit gecikmesini, kaynak çekişmesi tablosunu ve iş parçacığı başına
bloke sürelerini içerir.

## 4.8 Doğrulama ve sonuçlar

Modül, ana programdan bağımsız bir test programında beş senaryoyla doğrulanmıştır.
Testlerde kontrol aralığı 100 ms, eşik 300 ms olarak ayarlanmıştır.

| # | Senaryo | Beklenen | Sonuç |
|---|---|---|---|
| 1 | İki iş parçacığı A ve B kilitlerini zıt sırada alır (Deney 3 modeli), 4 saniye | Döngü tespit edilmeli, kurtarma sonrası ikisi de ilerlemeli | 8–9 kilitlenme tespit edildi ve hepsi kurtarıldı; iki iş parçacığı da 5–8 tur tamamladı |
| 2 | İki hibrit tüketicinin çıkış tamponları dolu (Deney 5 modeli) | Kapasite kilitlenmesi tespit edilmeli | Tespit edildi, grafik dosyası doğru yazıldı |
| 3 | Tüketici boş tamponda bekler, üretici çalışır | Kilitlenme sayılmamalı | Yanlış alarm verilmedi |
| 4 | Döngüdeki iş parçacıkları geri çekilmeyi desteklemiyor | Tespit edilmeli, kimse kurban seçilmemeli | Doğru davrandı |
| 5 | Gerçek mutex ve koşul değişkenli iki dolu tampon | Kapasite kilitlenmesi tespit edilmeli | Tespit edildi |

Tüm senaryolar üst üste yapılan çalıştırmalarda tutarlı biçimde geçmiştir.
300 ms eşikle ölçülen tespit gecikmesi ortalama yaklaşık 385 ms, en fazla 420 ms
olmuştur. Bu değer beklendiği gibi yaklaşık "eşik + bir kontrol aralığı"
kadardır. Varsayılan ayarlarla (eşik 1000 ms, aralık 200 ms) gecikmenin
1,0–1,2 saniye arasında olması beklenir.

**Deney sonuçları (60 saniyelik çalıştırmalar, varsayılan ayarlar):**

| Deney | Kilitlenme sayısı | Kilitlenme sıklığı (/dk) | Tür | Ort. tespit gecikmesi | Kurtarma |
|---|---|---|---|---|---|
| Deney 3 – Kilitlenme | 50 | 49,8 | Döngüsel bekleme (50/50) | 1.133,5 ms (1.122–1.193 ms) | 50/50 |
| Deney 5 – Döngüsel bağımlılık | 0 | 0 | – | – | – |
| Deney 1, 2, 4 (kontrol) | 0 | 0 | – | – | – |

Deney 3'teki 50 olayın hepsinde izleme modülü aynı döngüyü bulmuştur: C1, A
kilidini tutarken B'yi; C2 ise B kilidini tutarken A'yı beklemektedir
(C1 → B → C2 → A → C1). İki tamponun kilidi de bu döngüde tutulduğu için
diğer yedi iş parçacığı da durmuş ve her olayda 9 iş parçacığının tamamı kalıcı
olarak bloke raporlanmıştır. Kurban seçimi adil işlemiştir: C1 ve C2 25'er kez
kurban seçilmiştir. Ölçülen tespit gecikmesi, beklendiği gibi eşik ile bir kontrol
aralığının toplamı (1,0–1,2 s) kadardır.

Deney 5'te yapı döngüsel olmasına rağmen kilitlenme oluşmamıştır. Üreticiler
yavaş olduğu ve C9, C10 öğeleri sistemden çıkardığı için tamponlar hiç dolmamış,
dolayısıyla kapasite kilitlenmesinin koşulu sağlanmamıştır. Modül bu çalışmada
yanlış alarm vermemiş, ancak B tamponunu bekleyen C5–C8'in 3 saniyeyi aşan
blokelerini "uzun süredir bloke" uyarısı olarak raporlamıştır. Bu iş parçacıkları
60 saniye boyunca hiç öğe alamamıştır. Beklenen öğeyi üretecek iş parçacıkları
çalışmaya devam ettiği için bu bir kilitlenme değil, açlık (starvation) durumudur
(bkz. Bölüm 6.5). Kilitlenme beklenmeyen Deney 1, 2 ve 4'te de hiçbir yanlış alarm
verilmemiştir.

## 4.9 Sınırlamalar

- Tespit, bildirimlere dayanır. Bir kilit izleme modülüne bildirilmeden
  doğrudan alınırsa, o kilitten kaynaklanan kilitlenme görülemez. Hazır
  fonksiyonların kullanılması bu riski ortadan kaldırır.
- Eşikten kısa süren kilitlenmeler tanım gereği raporlanmaz. Kalıcı
  kilitlenmeler ise eninde sonunda eşiği aştığı için kaçırılmaz.
- Kapasite kilitlenmelerinde otomatik kurtarma yapılmaz (bkz. 4.5).
- Tek bir modül kilidi tüm bildirimleri sıraya koyar. Ölçülen iş yüklerinde
  (saniyede birkaç bin bildirim) bu bir darboğaz oluşturmaz. Çok yüksek iş
  yüklerinde iş parçacığı başına ayrı kayıt tutularak bu maliyet azaltılabilir.
