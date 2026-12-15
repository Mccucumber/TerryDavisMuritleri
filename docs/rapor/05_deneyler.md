# 5. Deneyler

## 5.1 Test ortamı ve yöntem

Deneyler, 13. nesil Intel Core i7-13620H işlemcili (16 mantıksal çekirdek) bir
dizüstü bilgisayarda, Docker üzerinde çalışan Linux ortamında (WSL2, çekirdek
6.6) yapılmıştır. Proje GCC 16.2 ile derlenmiştir. Her deney yönergeye uygun
olarak 60 saniye sürmüştür. Deneyler birbirini etkilemesin diye aynı anda değil,
art arda çalıştırılmıştır. Dosyaya yazma hızının ölçümleri bozmaması için çıktılar
önce Linux tarafındaki geçici alana yazılmış, deneyler bittikten sonra kopyalanmıştır.

Program her çalışmanın sonunda performans ve kilitlenme özetini kendisi
üretir. Bu bölümlerdeki değerlerin tamamı bu özetlerden ve olay kayıtlarından alınmıştır.

## 5.2 Deney düzenekleri

| Deney | Üretici | Tüketici | Tampon | Bağlantılar |
|---|---|---|---|---|
| 1 – Düşük yük | 2 (10 ms) | 2 (10 ms) | A[6] | Tümü A üzerinden |
| 2 – Yüksek yük | 10 (10 ms) | 10 (10 ms) | A[20] | Tümü A üzerinden |
| 3 – Kilitlenme | 4 (10 ms) | 5 (10 ms) | A[5], B[5] | P1, P2 → A; P3, P4 → B; C1: A → B; C2: B → A; C3, C4: A; C5: B |
| 4 – Darboğaz | 4 (50 ms) | 10 (10 ms) | A[5] | Tümü A üzerinden |
| 5 – Döngüsel bağımlılık | 2 (100 ms) | 10 (10 ms) | A[5], B[5] | P1, P2 → A; C1, C2: A → B; C3–C8: B → A; C9, C10: A |

Deney 1, 2, 4 ve 5'in yapısı yönergede verildiği gibidir. Deney 3'te bağlantıların
nasıl kurulacağı bize bırakılmıştır.

**Deney 3'ün tasarımı:** Normal çalışmada hibrit tüketici bir öğeyi alır, kilidi
bırakır ve ancak ondan sonra diğer tampona yazar. Aynı anda iki kilit tutmadığı
için kilit döngüsü oluşturamaz. Bu nedenle yapılandırma dosyasına, hibritlerin
ilk kilidi bırakmadan ikincisini istemesini sağlayan ek bir çalışma modu
eklenmiştir. Bu modda C1 önce A sonra B, C2 ise önce B sonra A kilidini ister.
İlk kilit tutulurken 10 ms beklenir; böylece karşı taraf kendi ilk kilidini
alacak zamanı bulur ve kilitlenme güvenilir biçimde oluşur.

## 5.3 Ölçülen metrikler

- **Verim:** Saniyede tampondan alınan öğe sayısı. Hibritlerin ara aktarımları da sayılır.
- **Ortalama kilit bekleme süresi:** Bir tampon kilidini almak için geçen süre.
- **Ortalama bloke süresi:** Tampon dolu ya da boş olduğu için yaşanan bir
  beklemenin ortalama uzunluğu.
- **CPU kullanımı:** Programın kullandığı işlemci süresinin çalışma süresine
  oranı. %100, bir çekirdeğin tam kullanımı demektir.
- **Kilitlenme sıklığı:** Dakikada tespit edilen kilitlenme sayısı.

## 5.4 Doğruluk kontrolü

Üretilen her sayı benzersiz olduğundan, kayıtlar incelenerek veri kaybı olup
olmadığı denetlenebilmektedir. Deney 1, 2 ve 4'te tampona yazılan bütün öğeler
(sırasıyla 11.732, 58.760 ve 4.776) tam olarak bir kez okunmuştur. Beş deneyin
hepsinde alınan ve bırakılan kilit sayıları eşittir ve program süre sonunda
düzgün kapanmıştır. Bu sonuçlar, karşılıklı dışlamanın deneyler boyunca
korunduğunu desteklemektedir.
