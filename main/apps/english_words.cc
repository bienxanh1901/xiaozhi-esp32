#include "english_words.h"

#include <iterator>
#include <utility>

#include "material_symbols.h"

namespace english {

namespace {

constexpr Word kColors[] = {
    {"red", "màu đỏ", 0xE53935},       {"blue", "màu xanh dương", 0x1E88E5},
    {"green", "màu xanh lá", 0x43A047}, {"yellow", "màu vàng", 0xFDD835},
    {"orange", "màu cam", 0xFB8C00},    {"purple", "màu tím", 0x8E24AA},
    {"pink", "màu hồng", 0xF06292},     {"brown", "màu nâu", 0x795548},
    {"black", "màu đen", 0x000000},     {"white", "màu trắng", 0xFFFFFF},
    {"gray", "màu xám", 0x9E9E9E},
};

constexpr Word kNumbers[] = {
    {"one", "số một"},   {"two", "số hai"},   {"three", "số ba"},   {"four", "số bốn"},
    {"five", "số năm"},  {"six", "số sáu"},   {"seven", "số bảy"},  {"eight", "số tám"},
    {"nine", "số chín"}, {"ten", "số mười"},
};

constexpr Word kThings[] = {
    {"house", "ngôi nhà", 0, MATERIAL_SYMBOLS_HOME},
    {"phone", "điện thoại", 0, MATERIAL_SYMBOLS_PHONE},
    {"camera", "máy ảnh", 0, MATERIAL_SYMBOLS_PHOTO_CAMERA},
    {"star", "ngôi sao", 0, MATERIAL_SYMBOLS_STAR},
    {"heart", "trái tim", 0, MATERIAL_SYMBOLS_FAVORITE},
    {"key", "chìa khóa", 0, MATERIAL_SYMBOLS_KEY},
    {"lock", "ổ khóa", 0, MATERIAL_SYMBOLS_LOCK},
    {"watch", "đồng hồ đeo tay", 0, MATERIAL_SYMBOLS_WATCH},
    {"headphones", "tai nghe", 0, MATERIAL_SYMBOLS_HEADPHONES},
    {"glasses", "cái kính", 0, MATERIAL_SYMBOLS_EYEGLASSES},
    {"letter", "lá thư", 0, MATERIAL_SYMBOLS_MAIL},
    {"robot", "người máy", 0, MATERIAL_SYMBOLS_ROBOT_2},
    {"alarm clock", "đồng hồ báo thức", 0, MATERIAL_SYMBOLS_ALARM},
    {"calendar", "quyển lịch", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"bell", "cái chuông", 0, MATERIAL_SYMBOLS_NOTIFICATIONS},
};

constexpr Word kAnimals[] = {
    {"cat", "con mèo"},       {"dog", "con chó"},     {"bird", "con chim"},
    {"fish", "con cá"},       {"duck", "con vịt"},    {"chicken", "con gà"},
    {"pig", "con lợn"},       {"cow", "con bò"},      {"horse", "con ngựa"},
    {"monkey", "con khỉ"},    {"elephant", "con voi"}, {"tiger", "con hổ"},
    {"rabbit", "con thỏ"},    {"bear", "con gấu"},
};

constexpr Word kFruits[] = {
    {"apple", "quả táo"},      {"banana", "quả chuối"},   {"orange", "quả cam"},
    {"mango", "quả xoài"},     {"grapes", "quả nho"},     {"watermelon", "dưa hấu"},
    {"lemon", "quả chanh"},    {"pineapple", "quả dứa"},  {"coconut", "quả dừa"},
    {"strawberry", "dâu tây"}, {"peach", "quả đào"},
};

constexpr Word kBody[] = {
    {"face", "khuôn mặt"}, {"tongue", "cái lưỡi"},  {"eye", "con mắt"}, {"ear", "cái tai"},
    {"nose", "cái mũi"}, {"mouth", "cái miệng"}, {"teeth", "răng"}, {"hand", "bàn tay"},
    {"foot", "bàn chân"}, {"arm", "cánh tay"}, {"leg", "cái chân"},
};

constexpr Word kFood[] = {
    {"bread", "bánh mì"},    {"rice", "cơm"},         {"egg", "quả trứng"},
    {"milk", "sữa"},         {"cake", "bánh ngọt"},   {"candy", "cái kẹo"},
    {"ice cream", "kem"},    {"pizza", "bánh pizza"}, {"noodles", "mì sợi"},
    {"cheese", "phô mai"},   {"cookie", "bánh quy"},  {"juice", "nước ép"},
    {"water", "nước"},
};

constexpr Word kVegetables[] = {
    {"carrot", "cà rốt"},       {"corn", "bắp ngô"},      {"potato", "khoai tây"},
    {"tomato", "cà chua"},      {"cucumber", "dưa chuột"}, {"onion", "củ hành"},
    {"garlic", "củ tỏi"},       {"chili", "quả ớt"},      {"mushroom", "cây nấm"},
    {"broccoli", "súp lơ xanh"}, {"eggplant", "cà tím"},
};

constexpr Word kVehicles[] = {
    {"car", "ô tô"},          {"bus", "xe buýt"},       {"bicycle", "xe đạp"},
    {"motorbike", "xe máy"},  {"train", "tàu hỏa"},     {"airplane", "máy bay"},
    {"boat", "con thuyền"},   {"ship", "tàu thủy"},     {"truck", "xe tải"},
    {"taxi", "xe taxi"},      {"rocket", "tên lửa"},    {"helicopter", "trực thăng"},
};

constexpr Word kNature[] = {
    {"sun", "mặt trời"},    {"moon", "mặt trăng"}, {"cloud", "đám mây"},
    {"rain", "cơn mưa"},    {"snow", "tuyết"},     {"rainbow", "cầu vồng"},
    {"tree", "cái cây"},    {"flower", "bông hoa"}, {"leaf", "chiếc lá"},
    {"mountain", "ngọn núi"}, {"sea", "biển"},     {"fire", "ngọn lửa"},
};

constexpr Word kClothes[] = {
    {"shirt", "cái áo"},     {"dress", "váy đầm"},   {"pants", "cái quần"},
    {"hat", "cái mũ"},       {"cap", "mũ lưỡi trai"}, {"shoes", "đôi giày"},
    {"boots", "đôi ủng"},    {"socks", "đôi tất"},   {"coat", "áo khoác"},
    {"scarf", "khăn quàng"}, {"gloves", "găng tay"}, {"bag", "cái túi"},
};

constexpr Word kFamily[] = {
    {"father", "bố"},          {"mother", "mẹ"},    {"baby", "em bé"},
    {"boy", "cậu bé"},         {"girl", "cô bé"},   {"grandfather", "ông"},
    {"grandmother", "bà"},     {"family", "gia đình"},
};

constexpr Word kSchool[] = {
    {"book", "quyển sách"},   {"notebook", "quyển vở"}, {"pencil", "bút chì"},
    {"pen", "bút bi"},        {"crayon", "bút sáp"},    {"ruler", "thước kẻ"},
    {"scissors", "cái kéo"},  {"backpack", "cặp sách"}, {"paint", "màu vẽ"},
    {"computer", "máy tính"}, {"teacher", "cô giáo"},   {"school", "trường học"},
};

constexpr Word kToys[] = {
    {"ball", "quả bóng"},     {"kite", "con diều"},      {"teddy bear", "gấu bông"},
    {"balloon", "bóng bay"},  {"gift", "món quà"},       {"drum", "cái trống"},
    {"guitar", "đàn ghi ta"}, {"puzzle", "trò xếp hình"}, {"doll", "búp bê"},
};

constexpr Word kJobs[] = {
    {"doctor", "bác sĩ"},        {"farmer", "nông dân"},      {"cook", "đầu bếp"},
    {"police", "cảnh sát"},      {"firefighter", "lính cứu hỏa"}, {"pilot", "phi công"},
    {"singer", "ca sĩ"},         {"artist", "họa sĩ"},        {"astronaut", "phi hành gia"},
    {"builder", "thợ xây"},
};

constexpr Word kFeelings[] = {
    {"happy", "vui vẻ"},      {"sad", "buồn"},          {"angry", "tức giận"},
    {"scared", "sợ hãi"},     {"tired", "mệt mỏi"},     {"sleepy", "buồn ngủ"},
    {"surprised", "ngạc nhiên"}, {"sick", "bị ốm"},     {"cold", "lạnh"},
    {"hot", "nóng"},          {"love", "yêu thương"},   {"silly", "tinh nghịch"},
};

constexpr Word kHome[] = {
    {"bed", "cái giường"},    {"chair", "cái ghế"},     {"door", "cửa ra vào"},
    {"window", "cửa sổ"},     {"light bulb", "bóng đèn"}, {"toilet", "bồn cầu"},
    {"bathtub", "bồn tắm"},   {"sofa", "ghế sô pha"},   {"mirror", "cái gương"},
    {"clock", "đồng hồ"},     {"television", "ti vi"},  {"broom", "cái chổi"},
    {"soap", "xà phòng"},     {"toothbrush", "bàn chải đánh răng"},
};

constexpr Word kSports[] = {
    {"soccer", "bóng đá"},       {"basketball", "bóng rổ"},  {"tennis", "quần vợt"},
    {"swimming", "bơi lội"},     {"running", "chạy bộ"},     {"badminton", "cầu lông"},
    {"volleyball", "bóng chuyền"}, {"baseball", "bóng chày"}, {"cycling", "đạp xe"},
    {"skating", "trượt băng"},   {"boxing", "đấm bốc"},      {"golf", "đánh gôn"},
};

constexpr Word kSea[] = {
    {"whale", "cá voi"},     {"dolphin", "cá heo"},   {"shark", "cá mập"},
    {"octopus", "bạch tuộc"}, {"crab", "con cua"},    {"turtle", "con rùa"},
    {"jellyfish", "con sứa"}, {"shrimp", "con tôm"},  {"seal", "hải cẩu"},
    {"penguin", "chim cánh cụt"},
};

constexpr Word kInsects[] = {
    {"butterfly", "con bướm"}, {"bee", "con ong"},       {"ant", "con kiến"},
    {"ladybug", "bọ rùa"},     {"spider", "con nhện"},   {"snail", "ốc sên"},
    {"worm", "con giun"},      {"mosquito", "con muỗi"}, {"fly", "con ruồi"},
    {"beetle", "bọ cánh cứng"}, {"caterpillar", "sâu bướm"},
};

constexpr Word kWeather[] = {
    {"sun", "mặt trời"},     {"rain", "mưa"},        {"cloud", "mây"},
    {"snow", "tuyết"},       {"wind", "gió"},        {"storm", "bão"},
    {"rainbow", "cầu vồng"}, {"lightning", "tia chớp"}, {"fog", "sương mù"},
    {"umbrella", "cái ô"},
};

constexpr Word kShapes[] = {
    {"circle", "hình tròn"},     {"square", "hình vuông"}, {"triangle", "hình tam giác"},
    {"star", "hình ngôi sao"},  {"heart", "hình trái tim"}, {"diamond", "hình thoi"},
};

constexpr Word kActions[] = {
    {"eat", "ăn"},     {"drink", "uống"},   {"sleep", "ngủ"},     {"read", "đọc"},
    {"write", "viết"}, {"sing", "hát"},     {"dance", "nhảy múa"}, {"laugh", "cười"},
    {"cry", "khóc"},   {"wave", "vẫy tay"},
};

constexpr Word kInstruments[] = {
    {"guitar", "đàn ghi-ta"},   {"piano", "đàn piano"},        {"drum", "cái trống"},
    {"violin", "đàn vi-ô-lông"}, {"trumpet", "kèn trumpet"},   {"saxophone", "kèn saxophone"},
    {"accordion", "đàn phong cầm"}, {"banjo", "đàn banjo"},  {"bell", "cái chuông"},
};

constexpr Word kBirds[] = {
    {"bird", "con chim"},   {"owl", "con cú"},       {"eagle", "đại bàng"},
    {"parrot", "con vẹt"},  {"swan", "thiên nga"},   {"flamingo", "hồng hạc"},
    {"peacock", "con công"}, {"penguin", "chim cánh cụt"}, {"duck", "con vịt"},
    {"chicken", "con gà"},
};

constexpr Word kPlaces[] = {
    {"house", "ngôi nhà"},    {"school", "trường học"}, {"hospital", "bệnh viện"},
    {"shop", "cửa hàng"},     {"park", "công viên"},    {"beach", "bãi biển"},
    {"castle", "lâu đài"},    {"mountain", "núi"},
};

constexpr Word kSummer[] = {
    {"sun", "mặt trời"},    {"hot", "nóng"},           {"sea", "biển"},
    {"beach", "bãi biển"},  {"swimming", "bơi lội"},   {"ice cream", "kem"},
    {"juice", "nước ép"},   {"watermelon", "dưa hấu"}, {"crab", "con cua"},
    {"boat", "con thuyền"}, {"umbrella", "cái ô"},
};

constexpr Word kWinter[] = {
    {"snow", "tuyết"},         {"snowman", "người tuyết"},   {"cold", "lạnh"},
    {"coat", "áo khoác"},      {"scarf", "khăn quàng"},      {"gloves", "găng tay"},
    {"hat", "cái mũ"},         {"boots", "đôi ủng"},         {"socks", "đôi tất"},
    {"skating", "trượt băng"}, {"penguin", "chim cánh cụt"},
};

constexpr Word kZoo[] = {
    {"lion", "sư tử"},          {"tiger", "con hổ"},       {"elephant", "con voi"},
    {"giraffe", "hươu cao cổ"}, {"zebra", "ngựa vằn"},     {"monkey", "con khỉ"},
    {"panda", "gấu trúc"},      {"kangaroo", "chuột túi"}, {"crocodile", "cá sấu"},
    {"snake", "con rắn"},       {"bear", "con gấu"},
};

constexpr Word kSpace[] = {
    {"sun", "mặt trời"},
    {"moon", "mặt trăng"},
    {"star", "ngôi sao"},
    {"earth", "trái đất"},
    {"planet", "hành tinh"},
    {"rocket", "tên lửa"},
    {"astronaut", "phi hành gia"},
    {"alien", "người ngoài hành tinh"},
    {"telescope", "kính thiên văn"},
};

// Phrases and sentences: the picture is an icon, the meaning says which one.
constexpr Word kGreetings[] = {
    {"Hello!", "xin chào", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"Goodbye!", "tạm biệt", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"Good morning!", "chào buổi sáng", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"Good afternoon!", "chào buổi chiều", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"Good night!", "chúc ngủ ngon", 0, MATERIAL_SYMBOLS_ALARM},
    {"How are you?", "bạn có khỏe không?", 0, MATERIAL_SYMBOLS_HELP},
    {"I'm fine.", "mình khỏe", 0, MATERIAL_SYMBOLS_CHECK_CIRCLE},
    {"Thank you!", "cảm ơn", 0, MATERIAL_SYMBOLS_FAVORITE},
    {"You're welcome.", "không có gì", 0, MATERIAL_SYMBOLS_FAVORITE},
    {"Sorry!", "xin lỗi", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"Please.", "làm ơn", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"Excuse me.", "xin phép", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"Nice to meet you!", "rất vui được gặp bạn", 0, MATERIAL_SYMBOLS_PERSON},
    {"See you later!", "hẹn gặp lại", 0, MATERIAL_SYMBOLS_CHAT_BUBBLE},
    {"What's your name?", "bạn tên là gì?", 0, MATERIAL_SYMBOLS_HELP},
    {"Happy birthday!", "chúc mừng sinh nhật", 0, MATERIAL_SYMBOLS_STAR},
};

constexpr Word kSentences[] = {
    {"Yes.", "vâng, có", 0, MATERIAL_SYMBOLS_CHECK},
    {"No.", "không", 0, MATERIAL_SYMBOLS_CLOSE},
    {"Stand up!", "đứng lên nào", 0, MATERIAL_SYMBOLS_ARROW_UPWARD},
    {"Sit down, please.", "mời ngồi xuống", 0, MATERIAL_SYMBOLS_ARROW_DOWNWARD},
    {"Come here!", "lại đây nào", 0, MATERIAL_SYMBOLS_PERSON},
    {"Look!", "nhìn này", 0, MATERIAL_SYMBOLS_SEARCH},
    {"Listen!", "nghe này", 0, MATERIAL_SYMBOLS_HEADPHONES},
    {"Be quiet!", "giữ trật tự", 0, MATERIAL_SYMBOLS_VOLUME_OFF},
    {"Let's play!", "cùng chơi nào", 0, MATERIAL_SYMBOLS_SPORTS_ESPORTS},
    {"Let's sing!", "cùng hát nào", 0, MATERIAL_SYMBOLS_MUSIC_NOTE},
    {"Wash your hands.", "rửa tay đi", 0, MATERIAL_SYMBOLS_CHECK_CIRCLE},
    {"Brush your teeth.", "đánh răng đi", 0, MATERIAL_SYMBOLS_CHECK_CIRCLE},
    {"Time to eat!", "đến giờ ăn rồi", 0, MATERIAL_SYMBOLS_SCHEDULE},
    {"Time for bed!", "đến giờ đi ngủ", 0, MATERIAL_SYMBOLS_ALARM},
    {"I'm hungry.", "mình đói", 0, MATERIAL_SYMBOLS_INFO},
    {"I'm thirsty.", "mình khát nước", 0, MATERIAL_SYMBOLS_INFO},
    {"I love you!", "mình yêu bạn", 0, MATERIAL_SYMBOLS_FAVORITE},
    {"Well done!", "giỏi lắm", 0, MATERIAL_SYMBOLS_STAR},
    {"Help me, please.", "giúp mình với", 0, MATERIAL_SYMBOLS_HELP},
    {"Can I go out?", "cho mình ra ngoài nhé?", 0, MATERIAL_SYMBOLS_ARROW_FORWARD},
};

constexpr Word kDays[] = {
    {"Monday", "thứ Hai"},   {"Tuesday", "thứ Ba"}, {"Wednesday", "thứ Tư"},
    {"Thursday", "thứ Năm"}, {"Friday", "thứ Sáu"}, {"Saturday", "thứ Bảy"},
    {"Sunday", "Chủ nhật"},
};

constexpr Word kMonths[] = {
    {"January", "tháng Một"},  {"February", "tháng Hai"},      {"March", "tháng Ba"},
    {"April", "tháng Tư"},     {"May", "tháng Năm"},           {"June", "tháng Sáu"},
    {"July", "tháng Bảy"},     {"August", "tháng Tám"},        {"September", "tháng Chín"},
    {"October", "tháng Mười"}, {"November", "tháng Mười Một"}, {"December", "tháng Mười Hai"},
};

constexpr Word kTime[] = {
    {"morning", "buổi sáng", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"afternoon", "buổi chiều", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"evening", "buổi tối", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"night", "ban đêm", 0, MATERIAL_SYMBOLS_ALARM},
    {"today", "hôm nay", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"tomorrow", "ngày mai", 0, MATERIAL_SYMBOLS_ARROW_FORWARD},
    {"yesterday", "hôm qua", 0, MATERIAL_SYMBOLS_ARROW_BACK},
    {"day", "ngày", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"week", "tuần", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"month", "tháng", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"year", "năm", 0, MATERIAL_SYMBOLS_CALENDAR_MONTH},
    {"hour", "giờ", 0, MATERIAL_SYMBOLS_SCHEDULE},
    {"minute", "phút", 0, MATERIAL_SYMBOLS_SCHEDULE},
    {"birthday", "sinh nhật", 0, MATERIAL_SYMBOLS_STAR},
};

constexpr Word kOpposites[] = {
    {"big", "to"},     {"small", "nhỏ"},        {"tall", "cao"},   {"short", "thấp"},
    {"fast", "nhanh"}, {"slow", "chậm"},        {"old", "cũ"},     {"new", "mới"},
    {"full", "đầy"},   {"empty", "trống rỗng"}, {"clean", "sạch"}, {"dirty", "bẩn"},
    {"wet", "ướt"},    {"dry", "khô"},          {"heavy", "nặng"}, {"light", "nhẹ"},
};

constexpr Word kPositions[] = {
    {"up", "lên trên", 0, MATERIAL_SYMBOLS_ARROW_UPWARD},
    {"down", "xuống dưới", 0, MATERIAL_SYMBOLS_ARROW_DOWNWARD},
    {"left", "bên trái", 0, MATERIAL_SYMBOLS_ARROW_BACK},
    {"right", "bên phải", 0, MATERIAL_SYMBOLS_ARROW_FORWARD},
    {"in", "ở trong"},
    {"on", "ở trên"},
    {"under", "ở dưới"},
    {"behind", "phía sau"},
    {"in front of", "phía trước"},
    {"next to", "bên cạnh"},
    {"between", "ở giữa"},
    {"near", "gần"},
    {"far", "xa"},
};

constexpr Word kQuestions[] = {
    {"What is this?", "đây là gì?", 0, MATERIAL_SYMBOLS_HELP},
    {"Who is that?", "kia là ai?", 0, MATERIAL_SYMBOLS_PERSON},
    {"Where is it?", "nó ở đâu?", 0, MATERIAL_SYMBOLS_LOCATION_ON},
    {"How old are you?", "bạn mấy tuổi?", 0, MATERIAL_SYMBOLS_STAR},
    {"What color is it?", "nó màu gì?", 0, MATERIAL_SYMBOLS_BRIGHTNESS_6},
    {"How many?", "bao nhiêu cái?", 0, MATERIAL_SYMBOLS_CALCULATE},
    {"What time is it?", "mấy giờ rồi?", 0, MATERIAL_SYMBOLS_SCHEDULE},
    {"Where are you?", "bạn ở đâu?", 0, MATERIAL_SYMBOLS_EXPLORE},
    {"Are you OK?", "bạn ổn chứ?", 0, MATERIAL_SYMBOLS_CHECK_CIRCLE},
    {"Do you like it?", "bạn có thích không?", 0, MATERIAL_SYMBOLS_FAVORITE},
    {"Can you help me?", "bạn giúp mình nhé?", 0, MATERIAL_SYMBOLS_CONTACT_SUPPORT},
    {"Why?", "tại sao?", 0, MATERIAL_SYMBOLS_INFO},
};

constexpr Word kTeens[] = {
    {"eleven", "số mười một"},    {"twelve", "số mười hai"},   {"thirteen", "số mười ba"},
    {"fourteen", "số mười bốn"},  {"fifteen", "số mười lăm"},  {"sixteen", "số mười sáu"},
    {"seventeen", "số mười bảy"}, {"eighteen", "số mười tám"}, {"nineteen", "số mười chín"},
    {"twenty", "số hai mươi"},
};

constexpr Word kTens[] = {
    {"ten", "số mười"},         {"twenty", "số hai mươi"},
    {"thirty", "số ba mươi"},   {"forty", "số bốn mươi"},
    {"fifty", "số năm mươi"},   {"sixty", "số sáu mươi"},
    {"seventy", "số bảy mươi"}, {"eighty", "số tám mươi"},
    {"ninety", "số chín mươi"}, {"one hundred", "số một trăm"},
};

constexpr Word kKitchen[] = {
    {"cup", "cái cốc"},   {"plate", "cái đĩa"},   {"bowl", "cái bát"},       {"spoon", "cái thìa"},
    {"fork", "cái nĩa"},  {"knife", "con dao"},   {"chopsticks", "đôi đũa"}, {"pot", "cái nồi"},
    {"pan", "cái chảo"},  {"bottle", "cái chai"}, {"glass", "cái ly"},       {"fridge", "tủ lạnh"},
    {"stove", "bếp nấu"}, {"table", "cái bàn"},
};

constexpr Word kPersonality[] = {
    {"kind", "tốt bụng"},     {"smart", "thông minh"},    {"brave", "dũng cảm"},
    {"funny", "vui tính"},    {"shy", "nhút nhát"},       {"friendly", "thân thiện"},
    {"lazy", "lười biếng"},   {"strong", "khỏe mạnh"},    {"polite", "lễ phép"},
    {"honest", "trung thực"}, {"helpful", "hay giúp đỡ"}, {"cute", "dễ thương"},
};

constexpr Word kClassroom[] = {
    {"Open your book.", "mở sách ra", 0, MATERIAL_SYMBOLS_EDIT_SQUARE},
    {"Close your book.", "gấp sách lại", 0, MATERIAL_SYMBOLS_CLOSE},
    {"Raise your hand.", "giơ tay lên", 0, MATERIAL_SYMBOLS_ARROW_UPWARD},
    {"Listen carefully.", "nghe kỹ nhé", 0, MATERIAL_SYMBOLS_HEADPHONES},
    {"Repeat after me.", "nhắc lại theo cô", 0, MATERIAL_SYMBOLS_REPEAT},
    {"Line up!", "xếp hàng nào", 0, MATERIAL_SYMBOLS_PERSON},
    {"Good job!", "làm tốt lắm", 0, MATERIAL_SYMBOLS_STAR},
    {"Clap your hands.", "vỗ tay nào", 0, MATERIAL_SYMBOLS_MUSIC_NOTE},
    {"Look at me.", "nhìn cô này", 0, MATERIAL_SYMBOLS_SEARCH},
    {"Don't run!", "đừng chạy", 0, MATERIAL_SYMBOLS_WARNING},
    {"Turn around.", "quay lại nào", 0, MATERIAL_SYMBOLS_REFRESH},
    {"Sit down.", "ngồi xuống", 0, MATERIAL_SYMBOLS_ARROW_DOWNWARD},
};

constexpr Word kAlphabet[] = {
    {"A", "chữ A"}, {"B", "chữ B"}, {"C", "chữ C"}, {"D", "chữ D"}, {"E", "chữ E"}, {"F", "chữ F"},
    {"G", "chữ G"}, {"H", "chữ H"}, {"I", "chữ I"}, {"J", "chữ J"}, {"K", "chữ K"}, {"L", "chữ L"},
    {"M", "chữ M"}, {"N", "chữ N"}, {"O", "chữ O"}, {"P", "chữ P"}, {"Q", "chữ Q"}, {"R", "chữ R"},
    {"S", "chữ S"}, {"T", "chữ T"}, {"U", "chữ U"}, {"V", "chữ V"}, {"W", "chữ W"}, {"X", "chữ X"},
    {"Y", "chữ Y"}, {"Z", "chữ Z"},
};

constexpr Topic kTopics[] = {
    {"Màu sắc", MATERIAL_SYMBOLS_BRIGHTNESS_6, 0xC62828, Picture::kColor, kColors,
     static_cast<int>(std::size(kColors))},
    {"Số đếm", MATERIAL_SYMBOLS_CALCULATE, 0x1565C0, Picture::kNumber, kNumbers,
     static_cast<int>(std::size(kNumbers))},
    {"Đồ vật", MATERIAL_SYMBOLS_KEY, 0x6A1B9A, Picture::kImage, kThings,
     static_cast<int>(std::size(kThings))},
    {"Con vật", MATERIAL_SYMBOLS_FAVORITE, 0x2E7D32, Picture::kImage, kAnimals,
     static_cast<int>(std::size(kAnimals))},
    {"Trái cây", MATERIAL_SYMBOLS_STAR, 0xEF6C00, Picture::kImage, kFruits,
     static_cast<int>(std::size(kFruits))},
    {"Cơ thể", MATERIAL_SYMBOLS_PERSON, 0x00838F, Picture::kImage, kBody,
     static_cast<int>(std::size(kBody))},
    {"Thức ăn", MATERIAL_SYMBOLS_FAVORITE, 0xD84315, Picture::kImage, kFood,
     static_cast<int>(std::size(kFood))},
    {"Rau củ", MATERIAL_SYMBOLS_STAR, 0x558B2F, Picture::kImage, kVegetables,
     static_cast<int>(std::size(kVegetables))},
    {"Xe cộ", MATERIAL_SYMBOLS_NAVIGATION, 0x283593, Picture::kImage, kVehicles,
     static_cast<int>(std::size(kVehicles))},
    {"Thiên nhiên", MATERIAL_SYMBOLS_EXPLORE, 0x0277BD, Picture::kImage, kNature,
     static_cast<int>(std::size(kNature))},
    {"Quần áo", MATERIAL_SYMBOLS_PERSON, 0xAD1457, Picture::kImage, kClothes,
     static_cast<int>(std::size(kClothes))},
    {"Gia đình", MATERIAL_SYMBOLS_HOME, 0x6D4C41, Picture::kImage, kFamily,
     static_cast<int>(std::size(kFamily))},
    {"Học tập", MATERIAL_SYMBOLS_EDIT_SQUARE, 0x4527A0, Picture::kImage, kSchool,
     static_cast<int>(std::size(kSchool))},
    {"Đồ chơi", MATERIAL_SYMBOLS_SPORTS_ESPORTS, 0x00695C, Picture::kImage, kToys,
     static_cast<int>(std::size(kToys))},
    {"Nghề nghiệp", MATERIAL_SYMBOLS_PERSON, 0x37474F, Picture::kImage, kJobs,
     static_cast<int>(std::size(kJobs))},
    {"Cảm xúc", MATERIAL_SYMBOLS_FAVORITE, 0xC2185B, Picture::kImage, kFeelings,
     static_cast<int>(std::size(kFeelings))},
    {"Trong nhà", MATERIAL_SYMBOLS_HOME, 0x8D6E63, Picture::kImage, kHome,
     static_cast<int>(std::size(kHome))},
    {"Thể thao", MATERIAL_SYMBOLS_SPORTS_ESPORTS, 0x2E7D32, Picture::kImage, kSports,
     static_cast<int>(std::size(kSports))},
    {"Biển cả", MATERIAL_SYMBOLS_EXPLORE, 0x01579B, Picture::kImage, kSea,
     static_cast<int>(std::size(kSea))},
    {"Côn trùng", MATERIAL_SYMBOLS_STAR, 0x9E9D24, Picture::kImage, kInsects,
     static_cast<int>(std::size(kInsects))},
    {"Thời tiết", MATERIAL_SYMBOLS_BRIGHTNESS_6, 0x0288D1, Picture::kImage, kWeather,
     static_cast<int>(std::size(kWeather))},
    {"Hình dạng", MATERIAL_SYMBOLS_STAR, 0x5E35B1, Picture::kImage, kShapes,
     static_cast<int>(std::size(kShapes))},
    {"Hành động", MATERIAL_SYMBOLS_PERSON, 0xE64A19, Picture::kImage, kActions,
     static_cast<int>(std::size(kActions))},
    {"Nhạc cụ", MATERIAL_SYMBOLS_MUSIC_NOTE, 0x8E24AA, Picture::kImage, kInstruments,
     static_cast<int>(std::size(kInstruments))},
    {"Các loài chim", MATERIAL_SYMBOLS_FAVORITE, 0x00796B, Picture::kImage, kBirds,
     static_cast<int>(std::size(kBirds))},
    {"Địa điểm", MATERIAL_SYMBOLS_LOCATION_ON, 0x455A64, Picture::kImage, kPlaces,
     static_cast<int>(std::size(kPlaces))},
    {"Mùa hè", MATERIAL_SYMBOLS_BRIGHTNESS_6, 0xF9A825, Picture::kImage, kSummer,
     static_cast<int>(std::size(kSummer))},
    {"Mùa đông", MATERIAL_SYMBOLS_DEVICE_THERMOSTAT, 0x1976D2, Picture::kImage, kWinter,
     static_cast<int>(std::size(kWinter))},
    {"Sở thú", MATERIAL_SYMBOLS_FAVORITE, 0x6D4C41, Picture::kImage, kZoo,
     static_cast<int>(std::size(kZoo))},
    {"Vũ trụ", MATERIAL_SYMBOLS_EXPLORE, 0x283593, Picture::kImage, kSpace,
     static_cast<int>(std::size(kSpace))},
    {"Chào hỏi", MATERIAL_SYMBOLS_CHAT_BUBBLE, 0x00897B, Picture::kIcon, kGreetings,
     static_cast<int>(std::size(kGreetings))},
    {"Câu thường dùng", MATERIAL_SYMBOLS_CHAT_BUBBLE, 0x5D4037, Picture::kIcon, kSentences,
     static_cast<int>(std::size(kSentences))},
    {"Thứ trong tuần", MATERIAL_SYMBOLS_CALENDAR_MONTH, 0x3949AB, Picture::kLetter, kDays,
     static_cast<int>(std::size(kDays))},
    {"Tháng", MATERIAL_SYMBOLS_CALENDAR_MONTH, 0x00838F, Picture::kLetter, kMonths,
     static_cast<int>(std::size(kMonths))},
    {"Thời gian", MATERIAL_SYMBOLS_SCHEDULE, 0x6A1B9A, Picture::kIcon, kTime,
     static_cast<int>(std::size(kTime))},
    {"Bảng chữ cái", MATERIAL_SYMBOLS_EDIT_SQUARE, 0x1565C0, Picture::kLetter, kAlphabet,
     static_cast<int>(std::size(kAlphabet))},
    {"Số 11 đến 20", MATERIAL_SYMBOLS_CALCULATE, 0x0D47A1, Picture::kNumber, kTeens,
     static_cast<int>(std::size(kTeens)), 11},
    {"Số tròn chục", MATERIAL_SYMBOLS_CALCULATE, 0x00695C, Picture::kNumber, kTens,
     static_cast<int>(std::size(kTens)), 10, 10},
    {"Trái nghĩa", MATERIAL_SYMBOLS_REPEAT, 0xEF6C00, Picture::kLetter, kOpposites,
     static_cast<int>(std::size(kOpposites))},
    {"Vị trí", MATERIAL_SYMBOLS_LOCATION_ON, 0x2E7D32, Picture::kImage, kPositions,
     static_cast<int>(std::size(kPositions))},
    {"Câu hỏi", MATERIAL_SYMBOLS_HELP, 0xAD1457, Picture::kIcon, kQuestions,
     static_cast<int>(std::size(kQuestions))},
    {"Trong lớp học", MATERIAL_SYMBOLS_EDIT_SQUARE, 0x4527A0, Picture::kIcon, kClassroom,
     static_cast<int>(std::size(kClassroom))},
    {"Nhà bếp", MATERIAL_SYMBOLS_HOME, 0x8D6E63, Picture::kLetter, kKitchen,
     static_cast<int>(std::size(kKitchen))},
    {"Tính cách", MATERIAL_SYMBOLS_PERSON, 0xC2185B, Picture::kLetter, kPersonality,
     static_cast<int>(std::size(kPersonality))},
};

}  // namespace

int TopicCount() { return static_cast<int>(std::size(kTopics)); }

const Topic& GetTopic(int index) { return kTopics[index]; }

int Quiz::CountGroups(const uint8_t* groups, int word_count) {
    int count = 0;
    for (int i = 0; i < word_count && i < kMaxWords; ++i) {
        bool seen = false;
        for (int j = 0; j < i && !seen; ++j)
            seen = groups[j] == groups[i];
        if (!seen)
            ++count;
    }
    return count;
}

void Quiz::Start(int word_count, Random random, const uint8_t* groups) {
    random_ = random;
    word_count_ = word_count < kChoices ? kChoices : word_count > kMaxWords ? kMaxWords : word_count;
    has_groups_ = groups != nullptr && CountGroups(groups, word_count_) >= kChoices;
    for (int i = 0; i < word_count_ && has_groups_; ++i)
        groups_[i] = groups[i];
    question_ = 0;
    score_ = 0;
    Shuffle();
    Ask();
}

void Quiz::Shuffle() {
    for (int i = 0; i < word_count_; ++i) order_[i] = i;
    for (int i = word_count_ - 1; i > 0; --i) {
        std::swap(order_[i], order_[random_() % (i + 1)]);
    }
    next_in_order_ = 0;
}

void Quiz::Ask() {
    if (next_in_order_ >= word_count_) {
        const int last = word_;
        Shuffle();
        // Do not ask the same word twice in a row across a reshuffle.
        if (order_[0] == last) std::swap(order_[0], order_[word_count_ - 1]);
    }
    word_ = order_[next_in_order_++];
    missed_ = false;
    answered_ = false;

    // The answer on a random button, other buttons different words.
    const int answer_at = random_() % kChoices;
    for (int i = 0; i < kChoices; ++i) {
        tried_[i] = false;
        if (i == answer_at) {
            choices_[i] = word_;
            continue;
        }
        int pick;
        bool taken;
        do {
            pick = random_() % word_count_;
            taken = pick == word_ || SameGroup(pick, word_);
            for (int j = 0; j < i; ++j) {
                taken = taken || choices_[j] == pick || SameGroup(choices_[j], pick);
            }
        } while (taken);
        choices_[i] = pick;
    }
}

Quiz::Result Quiz::Answer(int choice) {
    if (IsOver() || answered_ || choice < 0 || choice >= kChoices || tried_[choice]) {
        return Result::kIgnored;
    }
    tried_[choice] = true;
    if (choices_[choice] != word_) {
        missed_ = true;
        return Result::kWrong;
    }
    if (!missed_) ++score_;
    answered_ = true;
    return Result::kRight;
}

bool Quiz::Next() {
    if (IsOver() || !answered_) return false;
    ++question_;
    if (IsOver()) return false;
    Ask();
    return true;
}

namespace {

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
bool IsUpper(char c) { return c >= 'A' && c <= 'Z'; }

}  // namespace

bool Spelling::Fits(const char* word) {
    int length = 0;
    for (const char* c = word; *c != '\0'; ++c, ++length) {
        const char l = Lower(*c);
        if (l < 'a' || l > 'z')
            return false;
    }
    return length >= kMinLength && length <= kMaxLength;
}

int Spelling::CountFitting(const Word* words, int count) {
    int fitting = 0;
    for (int i = 0; i < count; ++i)
        fitting += Fits(words[i].en) ? 1 : 0;
    return fitting;
}

void Spelling::Start(const Word* words, int count, bool keep_first, Random random) {
    words_ = words;
    random_ = random;
    keep_first_ = keep_first;
    fitting_count_ = 0;
    for (int i = 0; i < count && fitting_count_ < Quiz::kMaxWords; ++i) {
        if (Fits(words[i].en))
            fitting_[fitting_count_++] = i;
    }
    question_ = 0;
    score_ = 0;
    word_ = -1;
    Shuffle();
    Ask();
}

void Spelling::Shuffle() {
    for (int i = 0; i < fitting_count_; ++i)
        order_[i] = fitting_[i];
    for (int i = fitting_count_ - 1; i > 0; --i) {
        std::swap(order_[i], order_[random_() % (i + 1)]);
    }
    // Not the same word twice in a row across a reshuffle.
    if (fitting_count_ > 1 && order_[0] == word_)
        std::swap(order_[0], order_[fitting_count_ - 1]);
    next_in_order_ = 0;
}

void Spelling::Ask() {
    if (fitting_count_ == 0) {
        question_ = kQuestions;  // Nothing to ask
        return;
    }
    if (next_in_order_ >= fitting_count_)
        Shuffle();
    word_ = order_[next_in_order_++];
    missed_ = false;
    answered_ = false;

    const char* en = words_[word_].en;
    int length = 0;
    while (en[length] != '\0')
        ++length;
    const int from = keep_first_ ? 1 : 0;
    missing_ = from + static_cast<int>(random_() % (length - from));
    const char letter = en[missing_];
    const bool upper = IsUpper(letter);

    answer_ = random_() % kChoices;
    for (int i = 0; i < kChoices; ++i) {
        tried_[i] = false;
        if (i == answer_) {
            choices_[i] = letter;
            continue;
        }
        char pick;
        bool taken;
        do {
            pick = static_cast<char>('a' + random_() % 26);
            taken = pick == Lower(letter);
            for (int j = 0; j < i; ++j)
                taken = taken || Lower(choices_[j]) == pick;
        } while (taken);
        choices_[i] = upper ? static_cast<char>(pick - 'a' + 'A') : pick;
    }
}

Spelling::Result Spelling::Answer(int choice) {
    if (IsOver() || answered_ || choice < 0 || choice >= kChoices || tried_[choice]) {
        return Result::kIgnored;
    }
    tried_[choice] = true;
    if (choice != answer_) {
        missed_ = true;
        return Result::kWrong;
    }
    if (!missed_)
        ++score_;
    answered_ = true;
    return Result::kRight;
}

bool Spelling::Next() {
    if (IsOver() || !answered_)
        return false;
    ++question_;
    if (IsOver())
        return false;
    Ask();
    return true;
}

}  // namespace english
