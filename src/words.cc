#include "words.h"

#include <pogue_overlay.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "third_party/imgui/imgui.h"
#include "third_party/imgui/imgui_internal.h"
#include "xenia/ui/shown.h"

namespace pogue {

namespace {

constexpr int COUNT = 27;

struct Words {
  const char* language;
  const char* texts[COUNT];
};

const Words WORDS[] = {
    {"en",
     {"OK",
      "Cancel",
      "Paste",
      "Player {n}",
      "Achievements",
      "Achievement unlocked",
      "Yes",
      "No",
      "The disc can't be read",
      "The game couldn't read something from its disc.",
      "Xbox Marketplace can't be reached.",
      "Do you want to play the full game until you quit it?",
      "Sign in",
      "Create a profile",
      "Create",
      "Controller {n}",
      "Pass code",
      "Enter your Xbox LIVE pass code.",
      "Secret achievement",
      "Its description is hidden.",
      "Unlocked on {date}",
      "Unlocked",
      "Show locked achievements",
      "This game has no achievements.",
      "The game says that something is wrong with Kinect.",
      "The game crashed. Quit it and start it again.",
      "The update installed for this game doesn't fit it and is left out."}},
    {"mi",
     {"OK",
      "Whakakore",
      "Whakapiri",
      "Kaitākaro {n}",
      "Paetae",
      "Kua wetekina he paetae",
      "Āe",
      "Kāo",
      "Kāore e taea te pānui te kōpae",
      "Kāore i taea e te kēmu tētahi mea te pānui mai i tōna kōpae.",
      "Kāore e taea te toro atu ki te Xbox Marketplace.",
      "Kei te hiahia koe ki te tākaro i te putanga katoa o te kēmu, kia puta rā anō koe i te kēmu?",
      "Takiuru",
      "Hangaia he kōtaha",
      "Hanga",
      "Pūmana kēmu {n}",
      "Waehere uru",
      "Tāurua tō waehere uru Xbox LIVE.",
      "Paetae muna",
      "Kua hunaia tōna whakaahuatanga.",
      "I wetekina i te {date}",
      "Kua wetekina",
      "Whakaaturia ngā paetae kāore anō kia wetekina",
      "Kāore he paetae o tēnei kēmu.",
      "E kī ana te kēmu kei te hē tētahi mea o te Kinect.",
      "I hinga te kēmu. Puta i te kēmu, ka tīmata anō ai.",
      "Kāore te whakahoutanga kua tāutahia mō tēnei kēmu e hāngai ana ki a ia, nō reira kāore e whakamahia."}},
    {"zh-CN",
     {"确定",
      "取消",
      "粘贴",
      "玩家 {n}",
      "成就",
      "已解锁成就",
      "是",
      "否",
      "无法读取光盘",
      "游戏无法从光盘读取部分内容。",
      "无法连接 Xbox Marketplace。",
      "要玩完整版，直到退出游戏为止吗？",
      "登录",
      "创建玩家资料",
      "创建",
      "手柄 {n}",
      "通行码",
      "请输入你的 Xbox LIVE 通行码。",
      "隐藏成就",
      "说明已隐藏。",
      "解锁时间：{date}",
      "已解锁",
      "显示未解锁的成就",
      "此游戏没有成就。",
      "游戏报告 Kinect 出现问题。",
      "游戏崩溃了。请退出后重新启动。",
      "为此游戏安装的更新与游戏不匹配，因此未使用。"}},
    {"zh-TW",
     {"確定",
      "取消",
      "貼上",
      "玩家 {n}",
      "成就",
      "已解鎖成就",
      "是",
      "否",
      "無法讀取光碟",
      "遊戲無法從光碟讀取部分內容。",
      "無法連線到 Xbox Marketplace。",
      "要玩完整版，直到結束遊戲為止嗎？",
      "登入",
      "建立個人檔案",
      "建立",
      "控制器 {n}",
      "通行碼",
      "請輸入您的 Xbox LIVE 通行碼。",
      "隱藏成就",
      "說明已隱藏。",
      "解鎖時間：{date}",
      "已解鎖",
      "顯示未解鎖的成就",
      "此遊戲沒有成就。",
      "遊戲回報 Kinect 發生問題。",
      "遊戲當機了。請結束後重新啟動。",
      "為此遊戲安裝的更新與遊戲不相符，因此未使用。"}},
    {"fr",
     {"OK",
      "Annuler",
      "Coller",
      "Joueur {n}",
      "Succès",
      "Succès débloqué",
      "Oui",
      "Non",
      "Impossible de lire le disque",
      "Le jeu n'a pas pu lire quelque chose sur son disque.",
      "Impossible de joindre le Xbox Marketplace.",
      "Voulez-vous jouer au jeu complet jusqu'à ce que vous le quittiez ?",
      "Se connecter",
      "Créer un profil",
      "Créer",
      "Manette {n}",
      "Code d'accès",
      "Saisissez votre code d'accès Xbox LIVE.",
      "Succès secret",
      "Sa description est masquée.",
      "Débloqué le {date}",
      "Débloqué",
      "Afficher les succès non débloqués",
      "Ce jeu n'a pas de succès.",
      "Le jeu signale un problème avec Kinect.",
      "Le jeu a planté. Quittez-le et relancez-le.",
      "La mise à jour installée pour ce jeu ne lui correspond pas et n'est pas utilisée."}},
    {"ru",
     {"OK",
      "Отмена",
      "Вставить",
      "Игрок {n}",
      "Достижения",
      "Достижение открыто",
      "Да",
      "Нет",
      "Не удаётся прочитать диск",
      "Игре не удалось прочитать что-то со своего диска.",
      "Не удаётся подключиться к Xbox Marketplace.",
      "Хотите играть в полную версию, пока не выйдете из игры?",
      "Войти",
      "Создать профиль",
      "Создать",
      "Контроллер {n}",
      "Код доступа",
      "Введите свой код доступа Xbox LIVE.",
      "Секретное достижение",
      "Описание скрыто.",
      "Открыто: {date}",
      "Открыто",
      "Показывать закрытые достижения",
      "В этой игре нет достижений.",
      "Игра сообщает о проблеме с Kinect.",
      "В игре произошёл сбой. Выйдите из неё и запустите её снова.",
      "Установленное обновление не подходит к этой игре и не используется."}},
    {"es",
     {"OK",
      "Cancelar",
      "Pegar",
      "Jugador {n}",
      "Logros",
      "Logro desbloqueado",
      "Sí",
      "No",
      "No se puede leer el disco",
      "El juego no pudo leer algo de su disco.",
      "No se puede conectar con Xbox Marketplace.",
      "¿Quieres jugar al juego completo hasta que salgas de él?",
      "Iniciar sesión",
      "Crear un perfil",
      "Crear",
      "Control {n}",
      "Código de acceso",
      "Escribe tu código de acceso de Xbox LIVE.",
      "Logro secreto",
      "Su descripción está oculta.",
      "Desbloqueado el {date}",
      "Desbloqueado",
      "Mostrar los logros bloqueados",
      "Este juego no tiene logros.",
      "El juego indica que hay un problema con Kinect.",
      "El juego falló. Sal de él y vuelve a iniciarlo.",
      "La actualización instalada para este juego no le corresponde y no se usa."}},
    {"pt-BR",
     {"OK",
      "Cancelar",
      "Colar",
      "Jogador {n}",
      "Conquistas",
      "Conquista desbloqueada",
      "Sim",
      "Não",
      "Não é possível ler o disco",
      "O jogo não conseguiu ler algo do disco dele.",
      "Não é possível acessar o Xbox Marketplace.",
      "Quer jogar o jogo completo até sair dele?",
      "Fazer login",
      "Criar um perfil",
      "Criar",
      "Controle {n}",
      "Código de acesso",
      "Digite seu código de acesso do Xbox LIVE.",
      "Conquista secreta",
      "A descrição está oculta.",
      "Desbloqueada em {date}",
      "Desbloqueada",
      "Mostrar as conquistas bloqueadas",
      "Este jogo não tem conquistas.",
      "O jogo informa que há um problema com o Kinect.",
      "Ocorreu uma falha no jogo. Saia dele e inicie-o de novo.",
      "A atualização instalada para este jogo não serve para ele e não é usada."}},
    {"de",
     {"OK",
      "Abbrechen",
      "Einfügen",
      "Spieler {n}",
      "Erfolge",
      "Erfolg freigeschaltet",
      "Ja",
      "Nein",
      "Die Disc kann nicht gelesen werden",
      "Das Spiel konnte etwas auf seiner Disc nicht lesen.",
      "Der Xbox Marketplace ist nicht erreichbar.",
      "Möchten Sie das vollständige Spiel spielen, bis Sie es beenden?",
      "Anmelden",
      "Profil erstellen",
      "Erstellen",
      "Controller {n}",
      "Zugangscode",
      "Geben Sie Ihren Xbox-LIVE-Zugangscode ein.",
      "Geheimer Erfolg",
      "Die Beschreibung ist ausgeblendet.",
      "Freigeschaltet am {date}",
      "Freigeschaltet",
      "Gesperrte Erfolge anzeigen",
      "Dieses Spiel hat keine Erfolge.",
      "Das Spiel meldet ein Problem mit Kinect.",
      "Das Spiel ist abgestürzt. Beenden Sie es und starten Sie es neu.",
      "Das für dieses Spiel installierte Update passt nicht dazu und wird nicht verwendet."}},
    {"ja",
     {"OK",
      "キャンセル",
      "貼り付け",
      "プレイヤー {n}",
      "実績",
      "実績を解除しました",
      "はい",
      "いいえ",
      "ディスクを読み取れません",
      "ゲームがディスクの一部を読み取れませんでした。",
      "Xbox Marketplace に接続できません。",
      "ゲームを終了するまで、完全版をプレイしますか？",
      "サインイン",
      "プロフィールを作成",
      "作成",
      "コントローラー {n}",
      "パスコード",
      "Xbox LIVE のパスコードを入力してください。",
      "秘密の実績",
      "説明は非表示です。",
      "解除日時：{date}",
      "解除済み",
      "未解除の実績を表示",
      "このゲームに実績はありません。",
      "Kinect に問題があるとゲームが報告しています。",
      "ゲームがクラッシュしました。終了して、もう一度起動してください。",
      "インストールされているアップデートは、このゲームに合わないため使用されません。"}},
    {"ko",
     {"확인",
      "취소",
      "붙여넣기",
      "플레이어 {n}",
      "도전 과제",
      "도전 과제 달성",
      "예",
      "아니요",
      "디스크를 읽을 수 없음",
      "게임이 디스크에서 일부 내용을 읽지 못했습니다.",
      "Xbox Marketplace에 연결할 수 없습니다.",
      "게임을 종료할 때까지 정식 버전을 플레이할까요?",
      "로그인",
      "프로필 만들기",
      "만들기",
      "컨트롤러 {n}",
      "암호 코드",
      "Xbox LIVE 암호 코드를 입력하세요.",
      "비밀 도전 과제",
      "설명이 숨겨져 있습니다.",
      "달성 일시: {date}",
      "달성함",
      "달성하지 못한 도전 과제 표시",
      "이 게임에는 도전 과제가 없습니다.",
      "게임에서 Kinect에 문제가 있다고 알렸습니다.",
      "게임이 충돌했습니다. 종료한 다음 다시 시작하세요.",
      "설치된 업데이트가 이 게임과 맞지 않아 사용하지 않습니다."}},
    {"it",
     {"OK",
      "Annulla",
      "Incolla",
      "Giocatore {n}",
      "Obiettivi",
      "Obiettivo sbloccato",
      "Sì",
      "No",
      "Impossibile leggere il disco",
      "Il gioco non è riuscito a leggere qualcosa dal suo disco.",
      "Impossibile raggiungere Xbox Marketplace.",
      "Vuoi giocare al gioco completo finché non esci?",
      "Accedi",
      "Crea un profilo",
      "Crea",
      "Controller {n}",
      "Codice di accesso",
      "Inserisci il tuo codice di accesso Xbox LIVE.",
      "Obiettivo segreto",
      "La descrizione è nascosta.",
      "Sbloccato il {date}",
      "Sbloccato",
      "Mostra gli obiettivi bloccati",
      "Questo gioco non ha obiettivi.",
      "Il gioco segnala un problema con Kinect.",
      "Il gioco si è arrestato in modo anomalo. Esci e riavvialo.",
      "L'aggiornamento installato per questo gioco non è adatto e non viene usato."}},
    {"pl",
     {"OK",
      "Anuluj",
      "Wklej",
      "Gracz {n}",
      "Osiągnięcia",
      "Odblokowano osiągnięcie",
      "Tak",
      "Nie",
      "Nie można odczytać płyty",
      "Gra nie mogła odczytać czegoś ze swojej płyty.",
      "Nie można połączyć się z Xbox Marketplace.",
      "Czy chcesz grać w pełną wersję, dopóki nie zakończysz gry?",
      "Zaloguj się",
      "Utwórz profil",
      "Utwórz",
      "Kontroler {n}",
      "Kod dostępu",
      "Wpisz swój kod dostępu Xbox LIVE.",
      "Sekretne osiągnięcie",
      "Opis jest ukryty.",
      "Odblokowano: {date}",
      "Odblokowane",
      "Pokazuj zablokowane osiągnięcia",
      "Ta gra nie ma osiągnięć.",
      "Gra zgłasza problem z Kinectem.",
      "Gra uległa awarii. Zakończ ją i uruchom ponownie.",
      "Zainstalowana aktualizacja nie pasuje do tej gry i nie jest używana."}},
    {"uk",
     {"OK",
      "Скасувати",
      "Вставити",
      "Гравець {n}",
      "Досягнення",
      "Досягнення відкрито",
      "Так",
      "Ні",
      "Не вдається прочитати диск",
      "Грі не вдалося прочитати щось зі свого диска.",
      "Не вдається з'єднатися з Xbox Marketplace.",
      "Хочете грати в повну версію, доки не вийдете з гри?",
      "Увійти",
      "Створити профіль",
      "Створити",
      "Контролер {n}",
      "Код доступу",
      "Введіть свій код доступу Xbox LIVE.",
      "Секретне досягнення",
      "Опис приховано.",
      "Відкрито: {date}",
      "Відкрито",
      "Показувати закриті досягнення",
      "У цій грі немає досягнень.",
      "Гра повідомляє про проблему з Kinect.",
      "У грі стався збій. Вийдіть із неї та запустіть її знову.",
      "Встановлене оновлення не підходить до цієї гри й не використовується."}},
    {"tr",
     {"Tamam",
      "İptal",
      "Yapıştır",
      "{n}. oyuncu",
      "Başarımlar",
      "Başarım açıldı",
      "Evet",
      "Hayır",
      "Disk okunamıyor",
      "Oyun, diskinden bir şeyi okuyamadı.",
      "Xbox Marketplace'e ulaşılamıyor.",
      "Oyundan çıkana kadar tam sürümü oynamak ister misiniz?",
      "Oturum aç",
      "Profil oluştur",
      "Oluştur",
      "{n}. kumanda",
      "Giriş kodu",
      "Xbox LIVE giriş kodunuzu girin.",
      "Gizli başarım",
      "Açıklaması gizli.",
      "Açıldığı tarih: {date}",
      "Açıldı",
      "Kilitli başarımları göster",
      "Bu oyunda başarım yok.",
      "Oyun, Kinect'te bir sorun olduğunu bildiriyor.",
      "Oyun çöktü. Oyundan çıkıp yeniden başlatın.",
      "Bu oyun için yüklenen güncelleme oyuna uymuyor ve kullanılmıyor."}},
    {"hi",
     {"ठीक है",
      "रद्द करें",
      "चिपकाएँ",
      "खिलाड़ी {n}",
      "उपलब्धियाँ",
      "उपलब्धि अनलॉक हुई",
      "हाँ",
      "नहीं",
      "डिस्क पढ़ी नहीं जा सकती",
      "गेम अपनी डिस्क का कुछ हिस्सा नहीं पढ़ सका.",
      "Xbox Marketplace तक पहुँचा नहीं जा सकता.",
      "क्या आप गेम बंद करने तक पूरा गेम खेलना चाहते हैं?",
      "साइन इन करें",
      "प्रोफ़ाइल बनाएँ",
      "बनाएँ",
      "कंट्रोलर {n}",
      "पास कोड",
      "अपना Xbox LIVE पास कोड डालें.",
      "गुप्त उपलब्धि",
      "इसका विवरण छिपा हुआ है.",
      "अनलॉक हुई: {date}",
      "अनलॉक हुई",
      "लॉक की हुई उपलब्धियाँ दिखाएँ",
      "इस गेम में उपलब्धियाँ नहीं हैं.",
      "गेम के अनुसार Kinect में कोई समस्या है.",
      "गेम क्रैश हो गया. उसे बंद करके फिर से शुरू करें.",
      "इस गेम के लिए इंस्टॉल किया गया अपडेट इससे मेल नहीं खाता, इसलिए उसे इस्तेमाल नहीं किया गया."}},
    {"id",
     {"OK",
      "Batal",
      "Tempel",
      "Pemain {n}",
      "Pencapaian",
      "Pencapaian terbuka",
      "Ya",
      "Tidak",
      "Cakram tidak dapat dibaca",
      "Game tidak dapat membaca sesuatu dari cakramnya.",
      "Xbox Marketplace tidak dapat dijangkau.",
      "Ingin memainkan game versi lengkap sampai Anda keluar?",
      "Masuk",
      "Buat profil",
      "Buat",
      "Kontroler {n}",
      "Kode sandi",
      "Masukkan kode sandi Xbox LIVE Anda.",
      "Pencapaian rahasia",
      "Deskripsinya disembunyikan.",
      "Terbuka pada {date}",
      "Terbuka",
      "Tampilkan pencapaian yang terkunci",
      "Game ini tidak memiliki pencapaian.",
      "Game melaporkan ada masalah dengan Kinect.",
      "Game mengalami crash. Keluar, lalu mulai lagi.",
      "Pembaruan yang diinstal untuk game ini tidak cocok dan tidak digunakan."}},
    {"vi",
     {"OK",
      "Hủy",
      "Dán",
      "Người chơi {n}",
      "Thành tựu",
      "Đã mở khóa thành tựu",
      "Có",
      "Không",
      "Không đọc được đĩa",
      "Game không đọc được một phần dữ liệu trên đĩa.",
      "Không thể kết nối với Xbox Marketplace.",
      "Bạn có muốn chơi bản đầy đủ cho đến khi thoát game không?",
      "Đăng nhập",
      "Tạo hồ sơ",
      "Tạo",
      "Tay cầm {n}",
      "Mã truy cập",
      "Nhập mã truy cập Xbox LIVE của bạn.",
      "Thành tựu bí mật",
      "Phần mô tả đang được ẩn.",
      "Mở khóa lúc: {date}",
      "Đã mở khóa",
      "Hiện các thành tựu chưa mở khóa",
      "Game này không có thành tựu.",
      "Game báo có vấn đề với Kinect.",
      "Game gặp sự cố. Hãy thoát rồi mở lại.",
      "Bản cập nhật đã cài không khớp với game này nên không được dùng."}},
    {"th",
     {"ตกลง",
      "ยกเลิก",
      "วาง",
      "ผู้เล่น {n}",
      "รางวัลความสำเร็จ",
      "ปลดล็อกรางวัลความสำเร็จแล้ว",
      "ใช่",
      "ไม่",
      "อ่านแผ่นไม่ได้",
      "เกมอ่านข้อมูลบางส่วนจากแผ่นไม่ได้",
      "เชื่อมต่อกับ Xbox Marketplace ไม่ได้",
      "ต้องการเล่นเกมฉบับเต็มจนกว่าจะออกจากเกมหรือไม่?",
      "เข้าสู่ระบบ",
      "สร้างโปรไฟล์",
      "สร้าง",
      "คอนโทรลเลอร์ {n}",
      "พาสโค้ด",
      "ใส่พาสโค้ด Xbox LIVE ของคุณ",
      "รางวัลความสำเร็จลับ",
      "คำอธิบายถูกซ่อนไว้",
      "ปลดล็อกเมื่อ {date}",
      "ปลดล็อกแล้ว",
      "แสดงรางวัลความสำเร็จที่ยังไม่ปลดล็อก",
      "เกมนี้ไม่มีรางวัลความสำเร็จ",
      "เกมแจ้งว่ามีปัญหากับ Kinect",
      "เกมขัดข้อง ออกจากเกมแล้วเปิดอีกครั้ง",
      "อัปเดตที่ติดตั้งไว้ไม่ตรงกับเกมนี้ จึงไม่ได้ใช้งาน"}},
    {"ar",
     {"موافق",
      "إلغاء",
      "لصق",
      "اللاعب {n}",
      "الإنجازات",
      "تم فتح إنجاز",
      "نعم",
      "لا",
      "تتعذّر قراءة القرص",
      "تعذّر على اللعبة قراءة شيء من قرصها.",
      "يتعذّر الوصول إلى Xbox Marketplace.",
      "هل تريد لعب النسخة الكاملة حتى الخروج من اللعبة؟",
      "تسجيل الدخول",
      "إنشاء ملف شخصي",
      "إنشاء",
      "وحدة التحكم {n}",
      "رمز المرور",
      "يُرجى إدخال رمز مرور Xbox LIVE الخاص بك.",
      "إنجاز سري",
      "الوصف مخفي.",
      "تاريخ الفتح: {date}",
      "مفتوح",
      "إظهار الإنجازات المقفلة",
      "لا توجد إنجازات في هذه اللعبة.",
      "تفيد اللعبة بوجود مشكلة في Kinect.",
      "تعطلت اللعبة. يُرجى الخروج منها ثم تشغيلها من جديد.",
      "التحديث المثبّت لهذه اللعبة لا يناسبها ولذلك لا يُستخدم."}},
    {"en-x-pirate",
     {"Aye",
      "Belay that",
      "Paste",
      "Player {n}",
      "Achievements",
      "Achievement plundered",
      "Aye",
      "Nay",
      "The disc can't be read",
      "The game couldn't read somethin' from its disc.",
      "There be no reachin' Xbox Marketplace.",
      "Do ye want to play the whole game till ye abandon ship?",
      "Sign in",
      "Make a profile",
      "Make it",
      "Controller {n}",
      "Pass code",
      "Give yer Xbox LIVE pass code.",
      "Secret achievement",
      "Its description be hidden.",
      "Plundered on {date}",
      "Plundered",
      "Show achievements not yet plundered",
      "This game has no achievements to plunder.",
      "The game says somethin' be wrong with Kinect.",
      "The game crashed on the rocks. Abandon ship an' start it again.",
      "The update installed fer this game don't fit it and be left out."}},
};

// The windows' lines are no wider than this many times their letters' size
constexpr float ACROSS = 32;
// The size of the letters, of the font's height, which is what windows count in
constexpr float LETTERS = 0.826f;

// The menu's fonts, for the languages the windows' font has no letters of. The console's threads ask for texts, and the
// window's draws them
std::mutex s_mutex;
PogueOverlay* s_overlay;
const Words* s_words = &WORDS[0];

const Words* Choose() {
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  std::string wanted = settings.language ? settings.language : "";
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (wanted.empty() && value) {
      wanted = value;
    }
  }
  std::replace(wanted.begin(), wanted.end(), '_', '-');
  wanted = wanted.substr(0, wanted.find_first_of(".@"));
  if (wanted.starts_with("zh")) {
    const bool traditional = wanted.starts_with("zh-TW") || wanted.starts_with("zh-HK") || wanted.starts_with("zh-MO") || wanted.starts_with("zh-Hant");
    wanted = traditional ? "zh-TW" : "zh-CN";
  } else if (wanted == "in" || wanted.starts_with("in-")) {
    wanted = "id";
  } else if (wanted == "pt" || wanted.starts_with("pt-")) {
    wanted = "pt-BR";
  }
  for (const Words& each : WORDS) {
    if (wanted == each.language) {
      return &each;
    }
  }
  wanted = wanted.substr(0, wanted.find('-'));
  for (const Words& each : WORDS) {
    if (wanted == each.language) {
      return &each;
    }
  }
  return &WORDS[0];
}

// One line of it, or null where there is no translation
const char* Find(const std::string& english) {
  for (int i = 0; i < COUNT; ++i) {
    if (english == WORDS[0].texts[i]) {
      return s_words->texts[i];
    }
  }
  return nullptr;
}

std::string Translate(const std::string& english, const std::string& value) {
  std::string text;
  bool found = false;
  for (size_t at = 0;;) {
    const size_t end = english.find('\n', at);
    const std::string line = english.substr(at, end == std::string::npos ? end : end - at);
    const char* translated = Find(line);
    found |= translated != nullptr;
    text += translated ? translated : line;
    if (end == std::string::npos) {
      break;
    }
    text += '\n';
    at = end + 1;
  }
  if (!found) {
    return english;
  }
  const size_t open = text.find('{'), close = text.find('}');
  if (open < close && close != std::string::npos) {
    text.replace(open, close + 1 - open, value);
  }
  std::lock_guard lock(s_mutex);
  // (called for every picture drawn)
  static std::map<std::string, std::string> known;
  if (const auto it = known.find(text); it != known.end()) {
    return it->second;
  }
  std::string out(text.size() * 3 + 1, '\0');
  out.resize(std::min(pogue_overlay_prepare(s_overlay, text.c_str(), ACROSS, out.data(), out.size()), out.size() - 1));
  return known.emplace(std::move(text), std::move(out)).first->second;
}

int HasLetter(ImFontAtlas*, ImFontConfig*, ImWchar letter) {
  if (letter < 0xE000 || letter > 0xF8FF) {
    return 0;
  }
  std::lock_guard lock(s_mutex);
  return pogue_overlay_letter(s_overlay, letter, 16, nullptr, nullptr, 0) ? int(letter) : 0;
}

bool LoadLetter(ImFontAtlas* atlas, ImFontConfig* source, ImFontBaked* baked, void*, int letter, ImFontGlyph* glyph,
                float* advance) {
  const float density = source->RasterizerDensity * baked->RasterizerDensity;
  const float size = baked->Size * LETTERS * density;
  PogueOverlayLetter line;
  std::vector<uint8_t> coverage;
  {
    std::lock_guard lock(s_mutex);
    if (!pogue_overlay_letter(s_overlay, uint32_t(letter), size, &line, nullptr, 0)) {
      return false;
    }
    if (advance) {
      *advance = line.advance / density;
      return true;
    }
    coverage.resize(size_t(line.width) * size_t(line.height));
    if (!pogue_overlay_letter(s_overlay, uint32_t(letter), size, &line, coverage.data(), coverage.size())) {
      return false;
    }
  }
  const ImFontAtlasRectId place = ImFontAtlasPackAddRect(atlas, line.width, line.height);
  if (place == ImFontAtlasRectId_Invalid) {
    return false;
  }
  ImTextureRect* rect = ImFontAtlasPackGetRect(atlas, place);
  const float base = IM_ROUND(baked->Ascent);
  glyph->AdvanceX = line.advance / density;
  glyph->X0 = float(line.left) / density;
  glyph->Y0 = base + float(line.top) / density;
  glyph->X1 = float(line.left + line.width) / density;
  glyph->Y1 = base + float(line.top + line.height) / density;
  glyph->Visible = true;
  glyph->PackId = place;
  ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, source, glyph, rect, coverage.data(), ImTextureFormat_Alpha8, line.width);
  return true;
}

void AddLetters(ImFontAtlas* fonts, float size) {
  static const ImFontLoader loader = [] {
    ImFontLoader own;
    own.Name = "pogue-overlay";
    own.FontSrcGetGlyphIndexFromCodepoint = HasLetter;
    own.FontBakedLoadGlyph = LoadLetter;
    return own;
  }();
  ImFontConfig config;
  config.MergeMode = true;
  config.FontLoader = &loader;
  config.SizePixels = size;
  fonts->AddFont(&config);
}

}  // namespace

void TranslateWindows() {
  if (s_overlay) {
    return;
  }
  s_words = Choose();
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  settings.language = s_words->language;
  settings.menu = settings.bar = false;
  s_overlay = pogue_overlay_new(&settings);
  xe::ui::translate = Translate;
  xe::ui::add_letters = AddLetters;
}

}  // namespace pogue
