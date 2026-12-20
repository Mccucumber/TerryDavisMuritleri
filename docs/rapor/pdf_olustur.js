#!/usr/bin/env node
/*
 * docs/rapor/pdf_olustur.js
 *
 * Rapor bolumlerini (docs/rapor/NN_*.md) sirayla birlestirip once tek bir
 * HTML dosyasina, ardindan Microsoft Edge veya Google Chrome'un "headless"
 * yazdirma ozelligiyle docs/REPORT.pdf dosyasina donusturur.
 *
 * Kullanim (proje kok dizininde):
 *   node docs/rapor/pdf_olustur.js
 *
 * Ek paket gerektirmez. Raporda kullanilan kadar Markdown desteklenir:
 * basliklar, paragraflar, madde ve numarali listeler, tablolar, gorseller,
 * girintili (4 bosluk) log ornekleri, **kalin**, *italik* ve `kod` yazilari.
 * '<' ile baslayan satirlar (ornegin kapak sayfasi) HTML olarak aynen alinir.
 *
 * Tarayici yolu otomatik bulunamazsa TARAYICI ortam degiskeniyle verilebilir.
 */
'use strict';

const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const RAPOR_DIZINI = __dirname;
const CIKTI_HTML = path.join(RAPOR_DIZINI, 'REPORT.html');
const CIKTI_PDF = path.join(RAPOR_DIZINI, '..', 'REPORT.pdf');

/* Yonergede istenen bolumler; eksik olanlar icin uyari verilir */
const BEKLENEN = ['00', '01', '02', '03', '04', '05', '06', '07'];

/* HTML ozel karakterlerini kacirir */
function kacir(metin) {
    return metin.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

/* Satir ici bicimler: `kod`, **kalin**, *italik* */
function satirIci(metin) {
    let s = kacir(metin);
    s = s.replace(/`([^`]+)`/g, '<code>$1</code>');
    s = s.replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>');
    s = s.replace(/(^|[^*])\*([^*\s][^*]*)\*(?!\*)/g, '$1<em>$2</em>');
    return s;
}

/* Tablo satirini hucrelere boler: "| a | b |" -> ["a", "b"] */
function hucreler(satir) {
    return satir.trim().replace(/^\|/, '').replace(/\|$/, '').split('|').map(h => h.trim());
}

/* Tek bir Markdown metnini HTML'e cevirir */
function mdToHtml(md) {
    const satirlar = md.replace(/\r\n/g, '\n').split('\n');
    const cikti = [];
    let i = 0;

    while (i < satirlar.length) {
        const satir = satirlar[i];

        /* Bos satir: blok ayiricidir */
        if (satir.trim() === '') { i++; continue; }

        /* Ham HTML (kapak sayfasi gibi) */
        if (satir.trimStart().startsWith('<')) {
            cikti.push(satir);
            i++;
            continue;
        }

        /* Basliklar */
        const baslik = satir.match(/^(#{1,4})\s+(.*)$/);
        if (baslik) {
            const n = baslik[1].length;
            cikti.push(`<h${n}>${satirIci(baslik[2])}</h${n}>`);
            i++;
            continue;
        }

        /* Girintili blok: log/terminal ornegi */
        if (/^ {4}/.test(satir)) {
            const blok = [];
            while (i < satirlar.length && (/^ {4}/.test(satirlar[i]) || satirlar[i].trim() === '')) {
                blok.push(satirlar[i].slice(4));
                i++;
            }
            while (blok.length && blok[blok.length - 1].trim() === '') blok.pop();
            cikti.push(`<pre>${kacir(blok.join('\n'))}</pre>`);
            continue;
        }

        /* Tablo: baslik satiri + ayirici satir */
        if (satir.trim().startsWith('|') && i + 1 < satirlar.length && /^\s*\|?\s*:?-{3,}/.test(satirlar[i + 1])) {
            const bas = hucreler(satir);
            i += 2;
            let html = '<table><thead><tr>' + bas.map(h => `<th>${satirIci(h)}</th>`).join('') + '</tr></thead><tbody>';
            while (i < satirlar.length && satirlar[i].trim().startsWith('|')) {
                html += '<tr>' + hucreler(satirlar[i]).map(h => `<td>${satirIci(h)}</td>`).join('') + '</tr>';
                i++;
            }
            cikti.push(html + '</tbody></table>');
            continue;
        }

        /* Gorsel: ![aciklama](dosya) -> sekil */
        const gorsel = satir.match(/^!\[([^\]]*)\]\(([^)]+)\)\s*$/);
        if (gorsel) {
            cikti.push(`<figure><img src="${gorsel[2]}" alt="${kacir(gorsel[1])}"></figure>`);
            i++;
            continue;
        }

        /* Alinti blogu */
        if (satir.startsWith('>')) {
            const blok = [];
            while (i < satirlar.length && satirlar[i].startsWith('>')) {
                blok.push(satirlar[i].replace(/^>\s?/, ''));
                i++;
            }
            cikti.push(`<blockquote>${satirIci(blok.join(' '))}</blockquote>`);
            continue;
        }

        /* Madde ve numarali listeler (devam satirlari girintilidir) */
        const liste = satir.match(/^(\s*)([-*]|\d+\.)\s+/);
        if (liste) {
            const numarali = /\d+\./.test(liste[2]);
            const ogeler = [];
            while (i < satirlar.length) {
                const s = satirlar[i];
                const m = s.match(/^\s*([-*]|\d+\.)\s+(.*)$/);
                if (m) {
                    ogeler.push(m[2]);
                } else if (s.trim() !== '' && /^\s+/.test(s) && ogeler.length) {
                    ogeler[ogeler.length - 1] += ' ' + s.trim();
                } else {
                    break;
                }
                i++;
            }
            const etiket = numarali ? 'ol' : 'ul';
            cikti.push(`<${etiket}>` + ogeler.map(o => `<li>${satirIci(o)}</li>`).join('') + `</${etiket}>`);
            continue;
        }

        /* Paragraf: bos satira veya baska bir bloga kadar */
        const paragraf = [];
        while (i < satirlar.length && satirlar[i].trim() !== '' &&
               !/^(#{1,4}\s|!\[|\||>|[-*]\s| {4})/.test(satirlar[i])) {
            paragraf.push(satirlar[i].trim());
            i++;
        }
        if (paragraf.length === 0) { paragraf.push(satir.trim()); i++; }
        const metin = paragraf.join(' ');
        /* Tamami italik olan paragraf sekil altyazisidir */
        if (/^\*[^*].*\*$/.test(metin)) {
            cikti.push(`<p class="altyazi">${satirIci(metin.slice(1, -1))}</p>`);
        } else {
            cikti.push(`<p>${satirIci(metin)}</p>`);
        }
    }
    return cikti.join('\n');
}

/* Sayfa duzeni: A4, 2,5 cm kenar bosluklari, 11 pt metin */
const CSS = `
@page { size: A4; margin: 2cm 2.2cm 2cm 2.2cm; }
body { font-family: "Times New Roman", Times, serif; font-size: 11pt; line-height: 1.38; color: #000; }
h1 { font-size: 15pt; margin: 0 0 8pt; break-after: avoid; }
h2 { font-size: 12.5pt; margin: 12pt 0 4pt; break-after: avoid; }
h3 { font-size: 11.5pt; margin: 10pt 0 4pt; break-after: avoid; }
p { margin: 0 0 6pt; text-align: justify; }
ul, ol { margin: 0 0 6pt; padding-left: 18pt; }
li { margin-bottom: 2pt; text-align: justify; }
table { border-collapse: collapse; width: 100%; margin: 6pt 0 8pt; font-size: 9.5pt; break-inside: avoid; }
th, td { border: 1px solid #555; padding: 3pt 5pt; text-align: left; vertical-align: top; }
th { background: #e8e8e8; }
pre { font-family: Consolas, "Courier New", monospace; font-size: 7.6pt; background: #f4f4f4; border: 1px solid #ccc; padding: 5pt; white-space: pre-wrap; break-inside: avoid; }
code { font-family: Consolas, "Courier New", monospace; font-size: 9.5pt; }
figure { margin: 8pt 0 2pt; text-align: center; break-inside: avoid; }
figure img { max-width: 80%; max-height: 6.6cm; }
p.altyazi { text-align: center; font-size: 9.5pt; font-style: italic; margin-bottom: 10pt; }
blockquote { margin: 0 0 6pt; padding-left: 8pt; border-left: 3px solid #999; color: #333; }
.bolum { break-before: auto; margin-top: 16pt; }
.bolum.ilk { break-before: page; margin-top: 0; }
.kapak { text-align: center; padding-top: 3cm; height: 22cm; }
.kapak .kurum { font-size: 14pt; font-weight: bold; line-height: 1.6; }
.kapak .ders { font-size: 13pt; margin-top: 1.6cm; line-height: 1.6; }
.kapak .baslik { font-size: 20pt; margin: 1.8cm 1cm 0.4cm; }
.kapak .tur { font-size: 13pt; font-style: italic; text-align: center; }
.kapak .grup { font-size: 13pt; font-weight: bold; margin-top: 1.6cm; text-align: center; }
.kapak table.uyeler { width: 70%; margin: 0.5cm auto; font-size: 11.5pt; }
.kapak .tarih { margin-top: 1.6cm; font-size: 12pt; text-align: center; }
`;

/* Tarayici (Edge/Chrome) yolunu bulur */
function tarayiciBul() {
    if (process.env.TARAYICI) return process.env.TARAYICI;
    const adaylar = [
        'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe',
        'C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe',
        'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
        '/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser', '/usr/bin/microsoft-edge',
        '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
    ];
    return adaylar.find(a => fs.existsSync(a));
}

function main() {
    const dosyalar = fs.readdirSync(RAPOR_DIZINI).filter(f => /^\d\d_.*\.md$/.test(f)).sort();
    const mevcut = dosyalar.map(f => f.slice(0, 2));
    const eksik = BEKLENEN.filter(n => !mevcut.includes(n));
    if (eksik.length) {
        console.warn('UYARI: su bolumler henuz yok: ' + eksik.join(', '));
    }

    /* Kapaktan sonra yeni sayfaya gecilir; diger bolumler sayfa kaybi olmasin
     * diye birbirinin ardindan akar (6-10 sayfa siniri) */
    const govde = dosyalar.map((f, idx) => {
        const md = fs.readFileSync(path.join(RAPOR_DIZINI, f), 'utf8');
        const sinif = idx === 0 ? '' : (idx === 1 ? 'bolum ilk' : 'bolum');
        return `<section class="${sinif}">\n${mdToHtml(md)}\n</section>`;
    }).join('\n');

    const html = `<!DOCTYPE html>
<html lang="tr"><head><meta charset="utf-8"><title>REPORT</title>
<style>${CSS}</style></head><body>
${govde}
</body></html>`;
    fs.writeFileSync(CIKTI_HTML, html, 'utf8');
    console.log('HTML yazildi: ' + CIKTI_HTML);

    const tarayici = tarayiciBul();
    if (!tarayici) {
        console.error('HATA: Edge veya Chrome bulunamadi. TARAYICI ortam degiskeniyle yolu verin.');
        process.exit(1);
    }
    const url = 'file:///' + CIKTI_HTML.replace(/\\/g, '/').replace(/^\//, '');
    execFileSync(tarayici, [
        '--headless', '--disable-gpu', '--no-pdf-header-footer',
        /* Acik olan tarayiciyla cakismamak icin gecici bir profil kullanilir */
        '--user-data-dir=' + path.join(require('os').tmpdir(), 'rapor_pdf_profil'),
        '--print-to-pdf=' + CIKTI_PDF, url,
    ], { stdio: 'ignore' });

    /* PDF'teki sayfa sayisini kaba bir aramayla bul ve 6-10 sinirini kontrol et */
    const pdf = fs.readFileSync(CIKTI_PDF, 'latin1');
    const sayfa = (pdf.match(/\/Type\s*\/Page[^s]/g) || []).length;
    console.log(`PDF yazildi: ${CIKTI_PDF} (${sayfa} sayfa)`);
    if (sayfa < 6 || sayfa > 10) {
        console.warn('UYARI: yonerge 6-10 sayfa istiyor.');
    }
    fs.unlinkSync(CIKTI_HTML);
}

main();
