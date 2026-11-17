#!/usr/bin/env python3
"""Reviewed common controls, navigation, and compact process-memory headings."""
import argparse
import json
import re
from pathlib import Path

from catalog import LOCDIR, LOCALES, markup, write_json
from bootstrap import base_text

KEYS = "Processes|Services|Network|Users|General|Options|Settings|Properties|Language|Close|Cancel|Apply|Save|Open|Refresh|Delete|Copy|Add|Edit|Search|Help|Restart|Exit|Name|Type|Value|Description|Memory|Private RAM|Commit|Working set|File|View|Tools|Run|Yes|No|Next|Back|Finish|Install|Uninstall|Retry|Browse|Default".split("|")
ROWS = {
"ja": "プロセス|サービス|ネットワーク|ユーザー|全般|オプション|設定|プロパティ|言語|閉じる|キャンセル|適用|保存|開く|更新|削除|コピー|追加|編集|検索|ヘルプ|再起動|終了|名前|種類|値|説明|メモリ|専用RAM|コミット|ワーキングセット|ファイル|表示|ツール|実行|はい|いいえ|次へ|戻る|完了|インストール|アンインストール|再試行|参照|既定",
"zh-CN": "进程|服务|网络|用户|常规|选项|设置|属性|语言|关闭|取消|应用|保存|打开|刷新|删除|复制|添加|编辑|搜索|帮助|重启|退出|名称|类型|值|说明|内存|专用RAM|提交|工作集|文件|查看|工具|运行|是|否|下一步|上一步|完成|安装|卸载|重试|浏览|默认",
"zh-TW": "處理程序|服務|網路|使用者|一般|選項|設定|內容|語言|關閉|取消|套用|儲存|開啟|重新整理|刪除|複製|新增|編輯|搜尋|說明|重新啟動|結束|名稱|類型|值|說明|記憶體|私人RAM|認可|工作集|檔案|檢視|工具|執行|是|否|下一步|上一步|完成|安裝|解除安裝|重試|瀏覽|預設",
"zh-HK": "處理程序|服務|網絡|使用者|一般|選項|設定|內容|語言|關閉|取消|套用|儲存|開啟|重新整理|刪除|複製|新增|編輯|搜尋|說明|重新啟動|結束|名稱|類型|值|說明|記憶體|私人RAM|認可|工作集|檔案|檢視|工具|執行|是|否|下一步|上一步|完成|安裝|解除安裝|重試|瀏覽|預設",
"hi": "प्रक्रियाएँ|सेवाएँ|नेटवर्क|उपयोगकर्ता|सामान्य|विकल्प|सेटिंग्स|गुण|भाषा|बंद करें|रद्द करें|लागू करें|सहेजें|खोलें|ताज़ा करें|हटाएँ|कॉपी करें|जोड़ें|संपादित करें|खोजें|सहायता|पुनः प्रारंभ|बाहर निकलें|नाम|प्रकार|मान|विवरण|मेमोरी|निजी RAM|कमिट|कार्य सेट|फ़ाइल|दृश्य|उपकरण|चलाएँ|हाँ|नहीं|अगला|पीछे|समाप्त|स्थापित करें|अनइंस्टॉल करें|पुनः प्रयास|ब्राउज़ करें|डिफ़ॉल्ट",
"es": "Procesos|Servicios|Red|Usuarios|General|Opciones|Configuración|Propiedades|Idioma|Cerrar|Cancelar|Aplicar|Guardar|Abrir|Actualizar|Eliminar|Copiar|Añadir|Editar|Buscar|Ayuda|Reiniciar|Salir|Nombre|Tipo|Valor|Descripción|Memoria|RAM privada|Confirmada|Conjunto de trabajo|Archivo|Ver|Herramientas|Ejecutar|Sí|No|Siguiente|Atrás|Finalizar|Instalar|Desinstalar|Reintentar|Examinar|Predeterminado",
"fr": "Processus|Services|Réseau|Utilisateurs|Général|Options|Paramètres|Propriétés|Langue|Fermer|Annuler|Appliquer|Enregistrer|Ouvrir|Actualiser|Supprimer|Copier|Ajouter|Modifier|Rechercher|Aide|Redémarrer|Quitter|Nom|Type|Valeur|Description|Mémoire|RAM privée|Engagée|Jeu de travail|Fichier|Affichage|Outils|Exécuter|Oui|Non|Suivant|Précédent|Terminer|Installer|Désinstaller|Réessayer|Parcourir|Par défaut",
"de": "Prozesse|Dienste|Netzwerk|Benutzer|Allgemein|Optionen|Einstellungen|Eigenschaften|Sprache|Schließen|Abbrechen|Übernehmen|Speichern|Öffnen|Aktualisieren|Löschen|Kopieren|Hinzufügen|Bearbeiten|Suchen|Hilfe|Neustarten|Beenden|Name|Typ|Wert|Beschreibung|Speicher|Privater RAM|Zugesichert|Arbeitssatz|Datei|Ansicht|Extras|Ausführen|Ja|Nein|Weiter|Zurück|Fertigstellen|Installieren|Deinstallieren|Wiederholen|Durchsuchen|Standard",
"pt-BR": "Processos|Serviços|Rede|Usuários|Geral|Opções|Configurações|Propriedades|Idioma|Fechar|Cancelar|Aplicar|Salvar|Abrir|Atualizar|Excluir|Copiar|Adicionar|Editar|Pesquisar|Ajuda|Reiniciar|Sair|Nome|Tipo|Valor|Descrição|Memória|RAM privada|Confirmada|Conjunto de trabalho|Arquivo|Exibir|Ferramentas|Executar|Sim|Não|Avançar|Voltar|Concluir|Instalar|Desinstalar|Tentar novamente|Procurar|Padrão",
"pt-PT": "Processos|Serviços|Rede|Utilizadores|Geral|Opções|Definições|Propriedades|Idioma|Fechar|Cancelar|Aplicar|Guardar|Abrir|Atualizar|Eliminar|Copiar|Adicionar|Editar|Pesquisar|Ajuda|Reiniciar|Sair|Nome|Tipo|Valor|Descrição|Memória|RAM privada|Confirmada|Conjunto de trabalho|Ficheiro|Ver|Ferramentas|Executar|Sim|Não|Seguinte|Anterior|Concluir|Instalar|Desinstalar|Tentar novamente|Procurar|Predefinição",
"ru": "Процессы|Службы|Сеть|Пользователи|Общие|Параметры|Настройки|Свойства|Язык|Закрыть|Отмена|Применить|Сохранить|Открыть|Обновить|Удалить|Копировать|Добавить|Изменить|Поиск|Справка|Перезапустить|Выход|Имя|Тип|Значение|Описание|Память|Частная RAM|Выделено|Рабочий набор|Файл|Вид|Инструменты|Выполнить|Да|Нет|Далее|Назад|Готово|Установить|Удалить|Повторить|Обзор|По умолчанию",
"ar": "العمليات|الخدمات|الشبكة|المستخدمون|عام|الخيارات|الإعدادات|الخصائص|اللغة|إغلاق|إلغاء|تطبيق|حفظ|فتح|تحديث|حذف|نسخ|إضافة|تحرير|بحث|مساعدة|إعادة التشغيل|خروج|الاسم|النوع|القيمة|الوصف|الذاكرة|RAM خاصة|ملتزم|مجموعة العمل|ملف|عرض|أدوات|تشغيل|نعم|لا|التالي|السابق|إنهاء|تثبيت|إلغاء التثبيت|إعادة المحاولة|استعراض|الافتراضي",
"id": "Proses|Layanan|Jaringan|Pengguna|Umum|Opsi|Pengaturan|Properti|Bahasa|Tutup|Batal|Terapkan|Simpan|Buka|Segarkan|Hapus|Salin|Tambah|Edit|Cari|Bantuan|Mulai ulang|Keluar|Nama|Jenis|Nilai|Deskripsi|Memori|RAM privat|Komit|Set kerja|Berkas|Tampilan|Alat|Jalankan|Ya|Tidak|Berikutnya|Kembali|Selesai|Instal|Hapus instalasi|Coba lagi|Telusuri|Bawaan",
"ko": "프로세스|서비스|네트워크|사용자|일반|옵션|설정|속성|언어|닫기|취소|적용|저장|열기|새로 고침|삭제|복사|추가|편집|검색|도움말|다시 시작|종료|이름|유형|값|설명|메모리|전용 RAM|커밋|작업 집합|파일|보기|도구|실행|예|아니요|다음|뒤로|마침|설치|제거|다시 시도|찾아보기|기본값",
"vi": "Tiến trình|Dịch vụ|Mạng|Người dùng|Chung|Tùy chọn|Cài đặt|Thuộc tính|Ngôn ngữ|Đóng|Hủy|Áp dụng|Lưu|Mở|Làm mới|Xóa|Sao chép|Thêm|Sửa|Tìm kiếm|Trợ giúp|Khởi động lại|Thoát|Tên|Loại|Giá trị|Mô tả|Bộ nhớ|RAM riêng|Cam kết|Tập làm việc|Tệp|Xem|Công cụ|Chạy|Có|Không|Tiếp|Quay lại|Hoàn tất|Cài đặt|Gỡ cài đặt|Thử lại|Duyệt|Mặc định",
"tr": "İşlemler|Hizmetler|Ağ|Kullanıcılar|Genel|Seçenekler|Ayarlar|Özellikler|Dil|Kapat|İptal|Uygula|Kaydet|Aç|Yenile|Sil|Kopyala|Ekle|Düzenle|Ara|Yardım|Yeniden başlat|Çıkış|Ad|Tür|Değer|Açıklama|Bellek|Özel RAM|Ayrılan|Çalışma kümesi|Dosya|Görünüm|Araçlar|Çalıştır|Evet|Hayır|İleri|Geri|Bitir|Yükle|Kaldır|Yeniden dene|Gözat|Varsayılan",
"it": "Processi|Servizi|Rete|Utenti|Generale|Opzioni|Impostazioni|Proprietà|Lingua|Chiudi|Annulla|Applica|Salva|Apri|Aggiorna|Elimina|Copia|Aggiungi|Modifica|Cerca|Aiuto|Riavvia|Esci|Nome|Tipo|Valore|Descrizione|Memoria|RAM privata|Impegnata|Working set|File|Visualizza|Strumenti|Esegui|Sì|No|Avanti|Indietro|Fine|Installa|Disinstalla|Riprova|Sfoglia|Predefinito",
"pl": "Procesy|Usługi|Sieć|Użytkownicy|Ogólne|Opcje|Ustawienia|Właściwości|Język|Zamknij|Anuluj|Zastosuj|Zapisz|Otwórz|Odśwież|Usuń|Kopiuj|Dodaj|Edytuj|Szukaj|Pomoc|Uruchom ponownie|Wyjście|Nazwa|Typ|Wartość|Opis|Pamięć|Prywatny RAM|Zatwierdzona|Zestaw roboczy|Plik|Widok|Narzędzia|Uruchom|Tak|Nie|Dalej|Wstecz|Zakończ|Zainstaluj|Odinstaluj|Ponów|Przeglądaj|Domyślne",
"cs": "Procesy|Služby|Síť|Uživatelé|Obecné|Možnosti|Nastavení|Vlastnosti|Jazyk|Zavřít|Zrušit|Použít|Uložit|Otevřít|Obnovit|Odstranit|Kopírovat|Přidat|Upravit|Hledat|Nápověda|Restartovat|Ukončit|Název|Typ|Hodnota|Popis|Paměť|Soukromá RAM|Potvrzeno|Pracovní sada|Soubor|Zobrazení|Nástroje|Spustit|Ano|Ne|Další|Zpět|Dokončit|Instalovat|Odinstalovat|Opakovat|Procházet|Výchozí",
"ms": "Proses|Perkhidmatan|Rangkaian|Pengguna|Umum|Pilihan|Tetapan|Sifat|Bahasa|Tutup|Batal|Guna|Simpan|Buka|Segar semula|Padam|Salin|Tambah|Sunting|Cari|Bantuan|Mula semula|Keluar|Nama|Jenis|Nilai|Perihalan|Memori|RAM peribadi|Komit|Set kerja|Fail|Paparan|Alat|Jalankan|Ya|Tidak|Seterusnya|Kembali|Selesai|Pasang|Nyahpasang|Cuba lagi|Semak imbas|Lalai",
"ro": "Procese|Servicii|Rețea|Utilizatori|General|Opțiuni|Setări|Proprietăți|Limbă|Închidere|Anulare|Aplicare|Salvare|Deschidere|Reîmprospătare|Ștergere|Copiere|Adăugare|Editare|Căutare|Ajutor|Repornire|Ieșire|Nume|Tip|Valoare|Descriere|Memorie|RAM privată|Angajată|Set de lucru|Fișier|Vizualizare|Instrumente|Executare|Da|Nu|Următorul|Înapoi|Finalizare|Instalare|Dezinstalare|Reîncercare|Răsfoire|Implicit",
}
UPDATE_ERRORS = {
    "ja": ("ハッシュの検証に失敗しました。更新を再度ダウンロードするには［再試行］をクリックしてください。", "署名の検証に失敗しました。更新を再度ダウンロードするには［再試行］をクリックしてください。"),
    "zh-CN": ("哈希校验失败。请点击重试以重新下载更新。", "签名校验失败。请点击重试以重新下载更新。"),
    "zh-TW": ("雜湊驗證失敗。請按一下重試以重新下載更新。", "簽章驗證失敗。請按一下重試以重新下載更新。"),
    "zh-HK": ("雜湊驗證失敗。請按一下重試以重新下載更新。", "簽章驗證失敗。請按一下重試以重新下載更新。"),
    "hi": ("हैश जाँच विफल हुई। अपडेट फिर से डाउनलोड करने के लिए पुनः प्रयास पर क्लिक करें।", "हस्ताक्षर जाँच विफल हुई। अपडेट फिर से डाउनलोड करने के लिए पुनः प्रयास पर क्लिक करें।"),
    "es": ("La comprobación del hash ha fallado. Pulse Reintentar para descargar la actualización de nuevo.", "La comprobación de la firma ha fallado. Pulse Reintentar para descargar la actualización de nuevo."),
    "fr": ("La vérification du hachage a échoué. Cliquez sur Réessayer pour télécharger à nouveau la mise à jour.", "La vérification de la signature a échoué. Cliquez sur Réessayer pour télécharger à nouveau la mise à jour."),
    "de": ("Die Hash-Prüfung ist fehlgeschlagen. Klicken Sie auf Wiederholen, um das Update erneut herunterzuladen.", "Die Signaturprüfung ist fehlgeschlagen. Klicken Sie auf Wiederholen, um das Update erneut herunterzuladen."),
    "pt-BR": ("A verificação do hash falhou. Clique em Tentar novamente para baixar a atualização outra vez.", "A verificação da assinatura falhou. Clique em Tentar novamente para baixar a atualização outra vez."),
    "pt-PT": ("A verificação do hash falhou. Clique em Tentar novamente para transferir a atualização outra vez.", "A verificação da assinatura falhou. Clique em Tentar novamente para transferir a atualização outra vez."),
    "ru": ("Проверка хеша не пройдена. Нажмите «Повторить», чтобы загрузить обновление ещё раз.", "Проверка подписи не пройдена. Нажмите «Повторить», чтобы загрузить обновление ещё раз."),
    "ar": ("فشل التحقق من التجزئة. انقر على إعادة المحاولة لتنزيل التحديث مجددًا.", "فشل التحقق من التوقيع. انقر على إعادة المحاولة لتنزيل التحديث مجددًا."),
    "id": ("Pemeriksaan hash gagal. Klik Coba lagi untuk mengunduh ulang pembaruan.", "Pemeriksaan tanda tangan gagal. Klik Coba lagi untuk mengunduh ulang pembaruan."),
    "ko": ("해시 검증에 실패했습니다. 업데이트를 다시 다운로드하려면 다시 시도를 클릭하세요.", "서명 검증에 실패했습니다. 업데이트를 다시 다운로드하려면 다시 시도를 클릭하세요."),
    "vi": ("Kiểm tra mã băm không thành công. Nhấn Thử lại để tải lại bản cập nhật.", "Kiểm tra chữ ký không thành công. Nhấn Thử lại để tải lại bản cập nhật."),
    "tr": ("Karma doğrulaması başarısız oldu. Güncellemeyi yeniden indirmek için Yeniden dene'ye tıklayın.", "İmza doğrulaması başarısız oldu. Güncellemeyi yeniden indirmek için Yeniden dene'ye tıklayın."),
    "it": ("La verifica dell'hash non è riuscita. Fare clic su Riprova per scaricare nuovamente l'aggiornamento.", "La verifica della firma non è riuscita. Fare clic su Riprova per scaricare nuovamente l'aggiornamento."),
    "pl": ("Weryfikacja skrótu nie powiodła się. Kliknij Ponów, aby pobrać aktualizację ponownie.", "Weryfikacja podpisu nie powiodła się. Kliknij Ponów, aby pobrać aktualizację ponownie."),
    "cs": ("Ověření kontrolního součtu selhalo. Kliknutím na Opakovat stáhněte aktualizaci znovu.", "Ověření podpisu selhalo. Kliknutím na Opakovat stáhněte aktualizaci znovu."),
    "ms": ("Semakan cincangan gagal. Klik Cuba lagi untuk memuat turun kemas kini semula.", "Semakan tandatangan gagal. Klik Cuba lagi untuk memuat turun kemas kini semula."),
    "ro": ("Verificarea hash-ului a eșuat. Apăsați Reîncercare pentru a descărca din nou actualizarea.", "Verificarea semnăturii a eșuat. Apăsați Reîncercare pentru a descărca din nou actualizarea."),
}
DEFAULT_LANGUAGE = {
    "ja": "既定（インストール設定 / Windows）", "zh-CN": "默认（安装设置 / Windows）",
    "zh-TW": "預設（安裝設定 / Windows）", "zh-HK": "預設（安裝設定 / Windows）",
    "hi": "डिफ़ॉल्ट (स्थापना / Windows)", "es": "Predeterminado (instalación / Windows)",
    "fr": "Par défaut (installation / Windows)", "de": "Standard (Installation / Windows)",
    "pt-BR": "Padrão (instalação / Windows)", "pt-PT": "Predefinição (instalação / Windows)",
    "ru": "По умолчанию (установка / Windows)", "ar": "الافتراضي (التثبيت / Windows)",
    "id": "Bawaan (instalasi / Windows)", "ko": "기본값 (설치 / Windows)",
    "vi": "Mặc định (cài đặt / Windows)", "tr": "Varsayılan (kurulum / Windows)",
    "it": "Predefinito (installazione / Windows)", "pl": "Domyślne (instalacja / Windows)",
    "cs": "Výchozí (instalace / Windows)", "ms": "Lalai (pemasangan / Windows)",
    "ro": "Implicit (instalare / Windows)",
}
SHORT_KEYS = "Tag|Top|Set|Pin|Raw|Fan|Max|Log".split("|")
SHORT_LABELS = {
    "ja": "タグ|先頭|設定|固定|生データ|ファン|最大|ログ",
    "zh-CN": "标签|顶部|设置|固定|原始|风扇|最大|日志",
    "zh-TW": "標籤|頂端|設定|釘選|原始|風扇|最大|記錄",
    "zh-HK": "標籤|頂端|設定|釘選|原始|風扇|最大|記錄",
    "hi": "टैग|शीर्ष|सेट करें|पिन करें|कच्चा|पंखा|अधिकतम|लॉग",
    "es": "Etiqueta|Arriba|Establecer|Fijar|Sin procesar|Ventilador|Máx.|Registro",
    "fr": "Balise|Haut|Définir|Épingler|Brut|Ventilateur|Max.|Journal",
    "de": "Kennung|Oben|Festlegen|Anheften|Roh|Lüfter|Max.|Protokoll",
    "pt-BR": "Etiqueta|Topo|Definir|Fixar|Bruto|Ventoinha|Máx.|Registro",
    "pt-PT": "Etiqueta|Topo|Definir|Fixar|Bruto|Ventoinha|Máx.|Registo",
    "ru": "Метка|Верх|Задать|Закрепить|Необработанные|Вентилятор|Макс.|Журнал",
    "ar": "وسم|أعلى|تعيين|تثبيت|خام|مروحة|أقصى|سجل",
    "id": "Label|Atas|Atur|Sematkan|Mentah|Kipas|Maks.|Log",
    "ko": "태그|맨 위|설정|고정|원시|팬|최대|로그",
    "vi": "Nhãn|Trên cùng|Đặt|Ghim|Thô|Quạt|Tối đa|Nhật ký",
    "tr": "Etiket|Üst|Ayarla|Sabitle|Ham|Fan|Maks.|Günlük",
    "it": "Etichetta|Alto|Imposta|Fissa|Grezzo|Ventola|Max.|Registro",
    "pl": "Znacznik|Góra|Ustaw|Przypnij|Surowe|Wentylator|Maks.|Dziennik",
    "cs": "Značka|Nahoru|Nastavit|Připnout|Nezpracované|Ventilátor|Max.|Protokol",
    "ms": "Label|Atas|Tetapkan|Semat|Mentah|Kipas|Maks.|Log",
    "ro": "Etichetă|Sus|Setare|Fixare|Brut|Ventilator|Max.|Jurnal",
}
CRITICAL_KEYS = "Suspend|Resume|Terminate|Thread|Threads|Heap|Heaps".split("|")
CRITICAL = {
    "ja": "一時停止|再開|終了|スレッド|スレッド|ヒープ|ヒープ",
    "zh-CN": "挂起|恢复|终止|线程|线程|堆|堆",
    "zh-TW": "暫停|繼續|終止|執行緒|執行緒|堆積|堆積",
    "zh-HK": "暫停|繼續|終止|執行緒|執行緒|堆積|堆積",
    "hi": "निलंबित करें|फिर शुरू करें|समाप्त करें|थ्रेड|थ्रेड|हीप|हीप",
    "es": "Suspender|Reanudar|Terminar|Hilo|Hilos|Montículo|Montículos",
    "fr": "Suspendre|Reprendre|Terminer|Fil d’exécution|Fils d’exécution|Tas|Tas",
    "de": "Anhalten|Fortsetzen|Beenden|Thread|Threads|Heap|Heaps",
    "pt-BR": "Suspender|Retomar|Encerrar|Thread|Threads|Área heap|Áreas heap",
    "pt-PT": "Suspender|Retomar|Terminar|Thread|Threads|Área heap|Áreas heap",
    "ru": "Приостановить|Возобновить|Завершить|Поток|Потоки|Куча|Кучи",
    "ar": "تعليق|استئناف|إنهاء|مؤشر ترابط|مؤشرات الترابط|كومة|أكوام",
    "id": "Tangguhkan|Lanjutkan|Akhiri|Utas|Utas|Heap|Heap",
    "ko": "일시 중단|다시 시작|종료|스레드|스레드|힙|힙",
    "vi": "Tạm dừng|Tiếp tục|Chấm dứt|Luồng|Luồng|Vùng nhớ heap|Vùng nhớ heap",
    "tr": "Askıya al|Sürdür|Sonlandır|İş parçacığı|İş parçacıkları|Öbek|Öbekler",
    "it": "Sospendi|Riprendi|Termina|Thread|Thread|Heap|Heap",
    "pl": "Wstrzymaj|Wznów|Zakończ|Wątek|Wątki|Sterta|Sterty",
    "cs": "Pozastavit|Pokračovat|Ukončit|Vlákno|Vlákna|Halda|Haldy",
    "ms": "Tangguhkan|Sambung semula|Tamatkan|Jalur|Jalur|Timbunan|Timbunan",
    "ro": "Suspendare|Reluare|Terminare|Fir|Fire|Zonă heap|Zone heap",
}
SHUTDOWN_SOURCE = "You are about to close one or more handles for a critical process with strict handle checks enabled. This will shut down the operating system immediately.\r\n\r\n"
SHUTDOWN_WARNING = {
    "ja": "厳密なハンドル検査が有効な重要なプロセスのハンドルを閉じようとしています。この操作を行うと、オペレーティングシステムが直ちに停止します。",
    "zh-CN": "您即将关闭启用了严格句柄检查的关键进程的一个或多个句柄。此操作将立即关闭操作系统。",
    "zh-TW": "您即將關閉已啟用嚴格控制代碼檢查之重要處理程序的一或多個控制代碼。此操作將立即關閉作業系統。",
    "zh-HK": "您即將關閉已啟用嚴格控制代碼檢查之重要處理程序的一或多個控制代碼。此操作將立即關閉作業系統。",
    "hi": "आप कड़े हैंडल जाँच वाले एक महत्वपूर्ण प्रक्रिया के एक या अधिक हैंडल बंद करने वाले हैं। इससे ऑपरेटिंग सिस्टम तुरंत बंद हो जाएगा।",
    "es": "Está a punto de cerrar uno o varios identificadores de un proceso crítico con comprobaciones estrictas de identificadores activadas. Esto apagará el sistema operativo inmediatamente.",
    "fr": "Vous allez fermer un ou plusieurs handles d’un processus critique dont les vérifications strictes des handles sont activées. Cette opération arrêtera immédiatement le système d’exploitation.",
    "de": "Sie sind dabei, ein oder mehrere Handles eines kritischen Prozesses mit aktivierter strenger Handle-Prüfung zu schließen. Dadurch wird das Betriebssystem sofort heruntergefahren.",
    "pt-BR": "Você está prestes a fechar um ou mais identificadores de um processo crítico com verificações rigorosas de identificadores ativadas. Isso desligará o sistema operacional imediatamente.",
    "pt-PT": "Está prestes a fechar um ou mais identificadores de um processo crítico com verificações rigorosas de identificadores ativadas. Isto desligará o sistema operativo imediatamente.",
    "ru": "Вы собираетесь закрыть один или несколько дескрипторов критического процесса, для которого включена строгая проверка дескрипторов. Это немедленно завершит работу операционной системы.",
    "ar": "أنت على وشك إغلاق مقبض واحد أو أكثر لعملية حرجة مع تفعيل عمليات التحقق الصارمة من المقابض. سيؤدي هذا إلى إيقاف تشغيل نظام التشغيل فورًا.",
    "id": "Anda akan menutup satu atau beberapa handle milik proses kritis yang mengaktifkan pemeriksaan handle ketat. Tindakan ini akan segera mematikan sistem operasi.",
    "ko": "엄격한 핸들 검사가 활성화된 중요 프로세스의 핸들을 하나 이상 닫으려고 합니다. 이 작업을 수행하면 운영 체제가 즉시 종료됩니다.",
    "vi": "Bạn sắp đóng một hoặc nhiều handle của tiến trình quan trọng đã bật kiểm tra handle nghiêm ngặt. Thao tác này sẽ tắt hệ điều hành ngay lập tức.",
    "tr": "Sıkı tanıtıcı denetimleri etkin olan kritik bir işlemin bir veya daha fazla tanıtıcısını kapatmak üzeresiniz. Bu, işletim sistemini hemen kapatacaktır.",
    "it": "Stai per chiudere uno o più handle di un processo critico con controlli rigorosi degli handle attivati. Questa operazione arresterà immediatamente il sistema operativo.",
    "pl": "Zamierzasz zamknąć co najmniej jeden uchwyt procesu krytycznego z włączoną ścisłą kontrolą uchwytów. Spowoduje to natychmiastowe zamknięcie systemu operacyjnego.",
    "cs": "Chystáte se zavřít jeden nebo více popisovačů kritického procesu se zapnutými přísnými kontrolami popisovačů. Tím se okamžitě vypne operační systém.",
    "ms": "Anda akan menutup satu atau lebih pemegang bagi proses kritikal dengan semakan pemegang ketat didayakan. Ini akan mematikan sistem pengendalian dengan serta-merta.",
    "ro": "Urmează să închideți unul sau mai multe handle-uri ale unui proces critic cu verificarea strictă a handle-urilor activată. Aceasta va opri imediat sistemul de operare.",
}

JAPANESE = {
    "Default (installation / Windows)": "既定（インストール設定 / Windows）",
    "Changes to settings will require a restart of System Informer.": "設定の変更を反映するには System Informer の再起動が必要です。",
    "Changes will require a restart of System Informer.": "変更を反映するには System Informer の再起動が必要です。",
    "Changes may require a restart to take effect.": "変更を反映するには再起動が必要な場合があります。",
    "System Informer Setup": "System Informer セットアップ",
    "System Informer Uninstall": "System Informer アンインストール",
    "Setup Options": "セットアップのオプション", "Shortcut Options": "ショートカットのオプション",
    "Installing": "インストール中", "Installation Complete": "インストール完了", "Setup Failed": "セットアップ失敗",
    "Welcome to the System Informer Setup Wizard": "System Informer セットアップ ウィザードへようこそ",
    "Welcome to the System Informer Uninstall Wizard": "System Informer アンインストール ウィザードへようこそ",
    "This will install System Informer on your computer. System Informer helps you monitor system resources, debug software, and detect malware.": "System Informer をコンピューターにインストールします。システムリソースの監視、ソフトウェアのデバッグ、マルウェアの検出に役立ちます。",
    "This will uninstall System Informer from your computer. System Informer helps you monitor system resources, debug software, and detect malware.": "System Informer をコンピューターからアンインストールします。システムリソースの監視、ソフトウェアのデバッグ、マルウェアの検出に役立つアプリケーションです。",
    "It is recommended you close all other applications before continuing.": "続行する前に、ほかのアプリケーションをすべて終了することをお勧めします。",
    "Click Next to continue, or Cancel to exit setup.": "続行するには［次へ］、終了するには［キャンセル］をクリックしてください。",
    "Click Next to continue, or Cancel to exit uninstallation.": "続行するには［次へ］、終了するには［キャンセル］をクリックしてください。",
    "Select Destination Location": "インストール先の選択", "Where should System Informer be installed?": "System Informer のインストール先を指定してください。",
    "Setup will install System Informer into the following folder.": "次のフォルダーに System Informer をインストールします。",
    "To continue, click Next. If you would like to select a different folder, click Browse.": "続行するには［次へ］をクリックしてください。別のフォルダーを選ぶには［参照］をクリックしてください。",
    "Choose Start Menu Folder": "スタートメニューフォルダーの選択",
    "Choose a Start Menu folder for System Informer shortcuts.": "System Informer のショートカットを作成するスタートメニューフォルダーを選んでください。",
    "Select an existing Start Menu folder or enter a name to create a new folder.": "既存のスタートメニューフォルダーを選ぶか、新しいフォルダー名を入力してください。",
    "Do not create Start Menu shortcuts": "スタートメニューにショートカットを作成しない",
    "Create desktop shortcut": "デスクトップにショートカットを作成する",
    "Please wait while Setup installs System Informer on your computer.": "System Informer をインストールしています。しばらくお待ちください。",
    "Completing the System Informer Setup Wizard": "System Informer セットアップ ウィザードの完了",
    "Setup has finished installing System Informer on your computer. The application may be launched by selecting the installed shortcuts.": "System Informer のインストールが完了しました。作成されたショートカットからアプリケーションを起動できます。",
    "Click Finish to exit Setup.": "［完了］をクリックしてセットアップを終了してください。",
    "Start System Informer": "System Informer を起動する", "System Informer Setup Wizard failed": "System Informer のセットアップに失敗しました",
    "Setup was unable to complete the operation.": "セットアップは操作を完了できませんでした。",
    "Click Retry to try again, or Cancel to exit Setup.": "再試行するには［再試行］、終了するには［キャンセル］をクリックしてください。",
    "Ready to Uninstall": "アンインストールの準備完了", "Setup is ready to remove System Informer from your computer.": "System Informer をコンピューターから削除する準備ができました。",
    "Click Uninstall to continue with the uninstallation, or click Back if you want to review or change any settings.": "［アンインストール］をクリックして削除を開始してください。設定を確認・変更するには［戻る］をクリックしてください。",
    "Remove application settings": "アプリケーションの設定を削除する",
    "System Informer is the default Task Manager:": "System Informer が既定のタスク マネージャーです：",
    "System Informer is not the default Task Manager:": "System Informer は既定のタスク マネージャーではありません：",
    "Make default...": "既定にする...", "Restore default...": "既定に戻す...",
    "Enable theme support (experimental)": "テーマを有効にする（試験的機能）",
    "Settings require a restart": "設定の反映には再起動が必要です",
    "Options require a restart": "オプションの反映には再起動が必要です",
    "Tag": "タグ", "Thread Stacks": "スレッドのスタック", "AppDomain": "アプリケーション ドメイン",
    "BackColor": "背景色", "ThreadId": "スレッドID", "ProcessId": "プロセスID", "WaitTime": "待機時間",
    "Process": "プロセス", "Service": "サービス", "Module": "モジュール", "Modules": "モジュール",
    "Thread": "スレッド", "Threads": "スレッド", "Thread Context": "スレッドのコンテキスト",
    "Thread Create": "スレッドの作成", "Thread Execute": "スレッドの実行", "Thread Exit": "スレッドの終了",
    "Thread ID": "スレッドID", "Thread Id": "スレッドID", "Thread name": "スレッド名",
    "Thread Stack": "スレッドのスタック", "Thread Stack Scan": "スレッドのスタックを走査",
    "Thread local storage": "スレッドローカルストレージ", "Search thread stacks": "スレッドのスタックを検索",
    "Go to thread": "スレッドへ移動", "Go to Thread": "スレッドへ移動",
    "Only kernel thread stacks": "カーネルのスレッドスタックのみ",
    "There are no threads to display.": "表示するスレッドはありません。",
    "There are no handles to display.": "表示するハンドルはありません。",
    "Worker thread context: Unknown": "ワーカースレッドのコンテキスト: 不明",
    "Worker thread start: Unknown": "ワーカースレッドの開始位置: 不明",
    "Handle": "ハンドル", "Handles": "ハンドル", "Handle count": "ハンドル数", "Handle value": "ハンドル値",
    "Handle Statistics": "ハンドルの統計", "Handle snapshots": "ハンドルのスナップショット",
    "Process handles": "プロセスのハンドル", "Registry handles": "レジストリのハンドル",
    "Find Handles or DLLs": "ハンドルまたはDLLを検索", "Find handles or DLLs": "ハンドルまたはDLLを検索",
    "Total handles found": "見つかったハンドルの合計", "GDI shared handle table": "GDI共有ハンドルテーブル",
    "Hide etw handles": "ETWハンドルを非表示", "Hide inherit handles": "継承ハンドルを非表示",
    "Hide protected handles": "保護されたハンドルを非表示", "Hide unnamed handles": "名前のないハンドルを非表示",
    "Highlight inherit handles": "継承ハンドルを強調表示", "Highlight protected handles": "保護されたハンドルを強調表示",
    "Closing handles may cause system instability and data corruption.": "ハンドルを閉じると、システムが不安定になったり、データが破損したりする場合があります。",
    "Setting handle attributes requires a connection to the kernel driver.": "ハンドルの属性を設定するには、カーネルドライバーへの接続が必要です。",
    "Affinity controls which CPUs threads are allowed to execute on.": "アフィニティは、スレッドの実行を許可する CPU を指定します。",
    "Token": "トークン", "Default token": "既定のトークン", "Linked Token": "リンクされたトークン",
    "Linked token": "リンクされたトークン", "Restore token": "トークンを復元",
    "Heap": "ヒープ", "Heaps": "ヒープ", "Heap Counters": "ヒープのカウンター", "Heap Size": "ヒープのサイズ",
    "Desktop heap": "デスクトップヒープ", "Flush heaps": "ヒープをフラッシュ",
    "NT Heap": "NTヒープ", "NT Heap (LFH)": "NTヒープ（LFH）", "NT Heap (Lookaside)": "NTヒープ（ルックアサイド）",
    "Segment Heap": "セグメントヒープ", "Segment Heap (LFH)": "セグメントヒープ（LFH）",
    "Segment Heap (Lookaside)": "セグメントヒープ（ルックアサイド）",
    "Resume": "再開", "resume": "再開", "Resume tree": "プロセスツリーを再開",
    "Suspend": "一時停止", "Suspend tree": "プロセスツリーを一時停止",
    "Reads": "読み取り", "Reads delta": "読み取り回数の差分", "Writes": "書き込み",
    "Writes delta": "書き込み回数の差分", "Disk reads": "ディスクの読み取り", "File reads": "ファイルの読み取り",
    "Mapped reads": "マップされた読み取り", "Metadata reads": "メタデータの読み取り",
    "Metadata disk reads": "メタデータのディスク読み取り", "Page reads delta": "ページ読み取りの差分",
    "I/O reads": "I/O読み取り", "I/O reads delta": "I/O読み取り回数の差分",
    "Page faults": "ページフォールト", "Page faults delta": "ページフォールトの差分",
    "Private bytes": "プライベートバイト", "Private Bytes": "プライベートバイト",
    "Private bytes delta": "プライベートバイトの差分", "Peak private bytes": "ピークプライベートバイト",
    "Commit charge": "コミットチャージ", "Shared commit": "共有コミット",
    "Show commit charge instead of physical memory in summary view": "概要表示で物理メモリの代わりにコミットチャージを表示する",
    "With handle data": "ハンドルのデータを含める", "With process and thread data": "プロセスとスレッドのデータを含める",
    "With thread info": "スレッド情報を含める", "With token information": "トークン情報を含める",
    "Stack%s (thread %lu)": "スタック%s（スレッド %lu）", "TEB%s (thread %lu)": "TEB%s（スレッド %lu）",
    "Shadow stack (thread %lu)": "シャドウスタック（スレッド %lu）",
    "thread %lu of %s": "スレッド %lu（%s）", "handle 0x%Ix (%s) in %s": "ハンドル 0x%Ix（%s、%s 内）",
    "WARNING": "警告", "ERROR": "エラー", "DISK": "ディスク", "NET": "ネットワーク",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--import-reviewed", type=Path, help="Import a reviewed {English: {locale: translation}} glossary")
    parser.add_argument("--import-locale-review", type=Path, nargs="+", help="Merge full-catalog review correction files and apply them to locale JSONs")
    args = parser.parse_args()
    reviewed_path = LOCDIR / "reviewed-terms.json"
    if args.import_reviewed:
        reviewed = json.loads(args.import_reviewed.read_text(encoding="utf-8-sig"))
        for source, translations in reviewed.items():
            if set(translations) != set(LOCALES): raise ValueError(f"Incomplete reviewed glossary locales: {source!r}")
            for locale, target in translations.items():
                if not isinstance(target, str) or not target.strip() or markup(source) != markup(target):
                    raise ValueError(f"Invalid reviewed glossary term: {locale}/{source!r}")
        previous = json.loads(reviewed_path.read_text(encoding="utf-8")) if reviewed_path.exists() else {}
        previous.update(reviewed)
        write_json(reviewed_path, previous)
    reviewed = json.loads(reviewed_path.read_text(encoding="utf-8")) if reviewed_path.exists() else {}
    sources = json.loads((LOCDIR / "sources.json").read_text(encoding="utf-8"))["messages"]
    if args.import_locale_review:
        by_locale = {}
        for path in args.import_locale_review:
            for source, translations in json.loads(path.read_text(encoding="utf-8-sig")).items():
                if source not in sources: raise ValueError(f"Review source is not in the UI inventory: {source!r}")
                for locale, target in translations.items():
                    if locale not in LOCALES or not isinstance(target, str) or not target.strip() or markup(source) != markup(target):
                        raise ValueError(f"Invalid full review correction: {locale}/{source!r}")
                    if source[:len(source)-len(source.lstrip())] != target[:len(target)-len(target.lstrip())] or source[len(source.rstrip()):] != target[len(target.rstrip()):]:
                        raise ValueError(f"Review changed boundary whitespace: {locale}/{source!r}")
                    by_locale.setdefault(locale, {})[source] = {locale: target}
        for locale, changes in by_locale.items():
            path = LOCDIR / f"reviewed-{locale}.json"
            current = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}
            current.update(changes); write_json(path, current)
    result = {}
    for locale in LOCALES:
        if locale == "en": continue
        values = ROWS[locale].split("|")
        assert len(values) == len(KEYS), (locale, len(values), len(KEYS))
        words = dict(zip(KEYS, values)); words.update({"RAM (WS)": "RAM (WS)", "OK": "OK", "System Informer": "System Informer", "Tls": "TLS"})
        critical = dict(zip(CRITICAL_KEYS, CRITICAL[locale].split("|")))
        words.update(critical)
        words.update({source.lower(): target for source, target in critical.items()})
        words[SHUTDOWN_SOURCE] = SHUTDOWN_WARNING[locale] + "\r\n\r\n"
        short = dict(zip(SHORT_KEYS, SHORT_LABELS[locale].split("|")))
        words.update(short)
        words["Fan RPM"] = short["Fan"] + " RPM"
        words["Hash check failed. Click Retry to download the update again."] = UPDATE_ERRORS[locale][0]
        words["Signature check failed. Click Retry to download the update again."] = UPDATE_ERRORS[locale][1]
        words["Default (installation / Windows)"] = DEFAULT_LANGUAGE[locale]
        if locale == "ja": words.update(JAPANESE)
        if locale == "ja":
            for kind, native in (("Desktop", "デスクトップ"), ("Process", "プロセス"), ("Thread", "スレッド")):
                words[f"Handle Create ({kind})"] = f"ハンドル作成（{native}）"
                words[f"Handle Duplicate ({kind})"] = f"ハンドル複製（{native}）"
        if locale == "ja":
            for source in sources:
                if source.startswith("RAM (WS) is the working set:"):
                    words[source] = "RAM (WS) はワーキングセットです。専用ページと共有ページを含む、現在 RAM に常駐するメモリを表します。Private Bytes（プライベート コミット）とは異なります。共有ページは複数のプロセスに表示されるため、プロセスやグループの合計は重複し、システム全体で固有の RAM 使用量にはなりません。グループ行の合計は展開・折りたたみにかかわらず同じです。"
                elif source.startswith("Commit is Private Bytes:"):
                    words[source] = "コミットは Private Bytes（プライベート バイト）、つまり専用にコミットされたメモリです。現在 RAM に常駐していないメモリも含むため、RAM 使用量とは異なります。グループ行にはグループ内のプロセスの合計が表示されます。"
                elif source.startswith("Private RAM is the private working set:"):
                    words[source] = "専用RAM はプライベート ワーキングセットです。他のプロセスと共有されず、RAM に常駐するメモリを表します。RAM 常駐の有無にかかわらず専用にコミットされたメモリを測る Private Bytes とは異なります。グループ行にはグループ内のプロセスの合計が表示されます。"
        if locale == "hi": words["Debug"] = "डीबग"
        if locale == "de": words.update({"App ID": "App-ID", "Tag Name": "Kennungsname"})
        if locale == "it": words["Working set"] = "Set di lavoro"
        if locale == "pt-BR": words["Cut"] = "Recortar"
        if locale == "pt-PT": words["Cut"] = "Cortar"
        if locale == "vi": words.update({"Layout": "Bố cục", "Plugin": "Tiện ích", "GeoLite Update": "Cập nhật GeoLite"})
        if locale == "id": words["GeoLite Update"] = "Pembaruan GeoLite"
        if locale in ("zh-CN", "zh-TW", "zh-HK"):
            words.update({"Tag": "标签" if locale == "zh-CN" else "標籤", "Thread Stacks": "线程堆栈" if locale == "zh-CN" else "執行緒堆疊"})
        for source, translations in reviewed.items():
            words[source] = words[source.lower()] = words[source.upper()] = translations[locale]
        folded_words = {source.casefold(): target for source, target in words.items()}
        folded_words.update({source.casefold(): translations[locale] for source, translations in reviewed.items()})
        exact = {}
        for source in sources:
            clean, suffix, mnemonics = base_text(source)
            lead = clean[:len(clean) - len(clean.lstrip())]; trail = clean[len(clean.rstrip()):]
            stripped = clean.strip()
            prefix_match = re.match(r"^[),\[\]\s]+", stripped)
            prefix = prefix_match[0] if prefix_match else ""
            if prefix: stripped = stripped[len(prefix):]
            punctuation = re.search(r"(?::|\.\.\.|…)$", stripped)
            key = stripped[:punctuation.start()] if punctuation else stripped
            if stripped.casefold() in folded_words: target = folded_words[stripped.casefold()]
            elif key.casefold() in folded_words: target = folded_words[key.casefold()] + (punctuation[0] if punctuation else "")
            else: continue
            target = lead + prefix + target + trail
            for mnemonic in mnemonics: target += f"(&{mnemonic})"
            exact[source] = target + suffix
        # These reviewed terms also apply to PH_FORMAT fragments and prose pieces
        # separated from protected format arguments. They need not be standalone
        # source messages, and are never added to the locale message inventory.
        exact.update(words)
        locale_review_path = LOCDIR / f"reviewed-{locale}.json"
        if locale_review_path.exists():
            exact.update({source: translations[locale] for source, translations in json.loads(locale_review_path.read_text(encoding="utf-8")).items()})
        result[locale] = exact
    write_json(LOCDIR / "overrides.json", result)
    if args.import_locale_review:
        for locale, overrides in result.items():
            path = LOCDIR / "locales" / f"{locale}.json"
            catalog = json.loads(path.read_text(encoding="utf-8"))
            catalog["messages"].update({source: target for source, target in overrides.items() if source in catalog["messages"]})
            write_json(path, catalog)
    print(f"Curated {sum(len(values) for values in result.values())} common UI translations")


if __name__ == "__main__": main()
