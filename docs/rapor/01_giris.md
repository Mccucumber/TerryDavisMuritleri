# 1. Giriş

Görev kuyrukları, veri hatları ve iş sıralayıcılar gibi pek çok sistemde bazı
iş parçacıkları iş üretir, bazıları da bu işi tüketir. İki taraf arasındaki
aktarım genellikle sınırlı boyutlu bir tampon üzerinden yapılır. Tamponun
eşzamanlı erişime karşı korunmaması yarış durumlarına (race condition), yanlış
korunması ise iş parçacıklarının birbirini sonsuza kadar beklediği kilitlenmelere
(deadlock) yol açar.

Bu projede, C dili ve POSIX iş parçacıklarıyla A ve B adlı iki sınırlı tampon
üzerinde çalışan bir üretici–tüketici sistemi geliştirilmiştir. Üreticiler belirli
aralıklarla tamsayı üretir, tüketiciler bu öğeleri alıp belirli bir süre işler.
Hibrit tüketiciler ise bir tampondan aldığı öğeyi diğer tampona aktarır. Tampon
boyutları, iş parçacıkları, aralarındaki bağlantılar, zamanlamalar ve çalışma
süresi bir yapılandırma dosyasından okunur. Tamponlar mutex ve koşul
değişkenleriyle korunur. Ayrı bir izleme modülü çalışma sırasında döngüsel
beklemeyi, bloke olmuş iş parçacıklarını ve kaynak çekişmesini tespit edip
kullanıcıya gösterir.

Raporun 2. bölümünde sistemin tasarımı, 3. bölümünde senkronizasyon yaklaşımı,
4. bölümünde kilitlenme tespit yöntemi anlatılmaktadır. 5. ve 6. bölümlerde
yönergedeki beş deney ve ölçülen performans değerlendirilmekte, 7. bölümde
sonuçlar özetlenmektedir.
