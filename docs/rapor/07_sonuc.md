# 7. Sonuç

Bu projede, sınırlı tamponlar üzerinden haberleşen üretici, tüketici ve hibrit iş
parçacıklarından oluşan, yapılandırma dosyasıyla yönetilebilen bir sistem
gerçekleştirilmiştir. Sistem ayrıca kilitlenmeleri çalışma sırasında tespit edip
çözebilen bir izleme modülü içermektedir.

Deneylerden çıkan başlıca sonuçlar şunlardır:

- Kritik bölge kısa tutulduğunda tek bir kilit, 20 iş parçacığıyla saniyede
  yaklaşık 980 öğelik yükü belirgin bir bekleme oluşturmadan taşımıştır.
- Verimi iş parçacığı sayısı değil, sistemin en yavaş aşaması belirler. Deney 4'te
  on tüketici, dört yavaş üreticinin hızını aşamamıştır.
- Kilitleri zıt sırada almak sistemi neredeyse tamamen durdurmuştur. Tespit ve
  kurtarma programın devam etmesini sağlamış, ancak verim kaybını önleyememiştir.
  Kilitlenmeyi sabit bir kilit sırasıyla önlemek, sonradan çözmekten daha ucuzdur.
- Kilitlenme olmaması, işin adil dağıldığı anlamına gelmez. Deney 5'te dört iş
  parçacığı hiç çalışamamıştır.

**Sınırlamalar:** Her deney bir kez çalıştırılmıştır; bu yüzden sonuçların
çalışmadan çalışmaya ne kadar değiştiği ölçülmemiştir. Ölçümler tek bir
bilgisayarda ve sanallaştırılmış bir Linux ortamında yapılmıştır. Verim ve bekleme
süreleri, her olayın kaydedilmesinin getirdiği ek yükü de içerir.

**Geliştirme önerileri:** Bekleyen iş parçacıklarının sırayla uyandırılması
açlığı giderebilir. Deneylerin birkaç kez tekrarlanması ve farklı tespit
eşiklerinin karşılaştırılması da daha güvenilir sonuçlar sağlayacaktır.
