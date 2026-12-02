#!/usr/bin/env python3
"""Russian r45 guide and Hub artwork, built from actual production renderer captures."""
from pathlib import Path
import re,shutil,os
from reportlab.pdfgen import canvas
from reportlab.platypus import SimpleDocTemplate,Paragraph,Spacer,PageBreak,Table,TableStyle,Image,KeepTogether
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.colors import HexColor,Color
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.enums import TA_LEFT
from PIL import Image as PI,ImageDraw,ImageFont
root=Path(__file__).resolve().parents[1];tag='1.0';out=root/'output/pdf';out.mkdir(parents=True,exist_ok=True);screens=root/'qa/screens';site=root/'site'
fonts=Path('/System/Library/Fonts/Supplemental')
pdfmetrics.registerFont(TTFont('CT',str(fonts/'Arial.ttf')));pdfmetrics.registerFont(TTFont('CTB',str(fonts/'Arial Bold.ttf')))
pdfmetrics.registerFontFamily('CT',normal='CT',bold='CTB',italic='CT',boldItalic='CTB')
A=HexColor('#F5A000');D=HexColor('#211800');P=HexColor('#FFF2D2');G=HexColor('#322B20');B=HexColor('#6C5328')
body=ParagraphStyle('body',fontName='CT',fontSize=10.5,leading=16,textColor=D,spaceAfter=9)
small=ParagraphStyle('small',parent=body,fontSize=9,leading=13,textColor=B)
h1=ParagraphStyle('h1',fontName='CTB',fontSize=28,leading=31,textColor=D,spaceAfter=16)
h2=ParagraphStyle('h2',fontName='CTB',fontSize=14,leading=19,textColor=D,spaceBefore=12,spaceAfter=8)
cell=ParagraphStyle('cell',parent=body,fontSize=9.4,leading=13,spaceAfter=0)
headcell=ParagraphStyle('hc',parent=cell,fontName='CTB',textColor=P)
W,H=595.276,841.89;WIDTH=W-80;story=[];sections=[]
def p(t,style=body):
 assert not re.search('[\u2013\u2014]',t),t
 return Paragraph(t.replace('r45',tag),style)
def text(t,style=body):story.append(p(t,style))
def heading(t):story.append(p(t,h2))
def table(rows,widths=None,headers=None):
 data=[]
 if headers:data.append([p(x,headcell) for x in headers])
 data += [[p(str(x),cell) for x in row] for row in rows]
 t=Table(data,colWidths=widths or [WIDTH*.34,WIDTH*.66],hAlign='LEFT',repeatRows=1 if headers else 0)
 style=[('VALIGN',(0,0),(-1,-1),'TOP'),('LEFTPADDING',(0,0),(-1,-1),10),('RIGHTPADDING',(0,0),(-1,-1),10),('TOPPADDING',(0,0),(-1,-1),8),('BOTTOMPADDING',(0,0),(-1,-1),8),('LINEBELOW',(0,0),(-1,-1),.5,HexColor('#D8BE89'))]
 if headers:style += [('BACKGROUND',(0,0),(-1,0),G),('ROWBACKGROUNDS',(0,1),(-1,-1),[HexColor('#FFE3A6'),P])]
 else:style += [('ROWBACKGROUNDS',(0,0),(-1,-1),[HexColor('#FFE3A6'),P])]
 t.setStyle(TableStyle(style));story.extend([t,Spacer(1,12)])
def screenshot(name,caption,description):
 im=Image(str(screens/(name+'.png')),width=172,height=172)
 right=[p(caption,h2),p(description)]
 t=Table([[im,right]],colWidths=[188,WIDTH-188]);t.setStyle(TableStyle([('VALIGN',(0,0),(-1,-1),'TOP'),('LEFTPADDING',(0,0),(-1,-1),0),('RIGHTPADDING',(0,0),(-1,-1),12),('TOPPADDING',(0,0),(-1,-1),0),('BOTTOMPADDING',(0,0),(-1,-1),12)]));story.append(t)
def section(title,kicker):
 if story:story.append(PageBreak())
 sections.append(title);story.extend([p(kicker,small),p(title,h1)])
def note(t):
 q=Table([[p(t,cell)]],colWidths=[WIDTH]);q.setStyle(TableStyle([('BACKGROUND',(0,0),(-1,-1),HexColor('#FFD071')),('BOX',(0,0),(-1,-1),.6,HexColor('#B47A13')),('LEFTPADDING',(0,0),(-1,-1),12),('RIGHTPADDING',(0,0),(-1,-1),12),('TOPPADDING',(0,0),(-1,-1),10),('BOTTOMPADDING',(0,0),(-1,-1),10)]));story.extend([q,Spacer(1,12)])
# Cover is drawn by the canvas callback. A spacer reserves its page.
story.append(Spacer(1,650))
section('Начать играть','01 / ПЕРВЫЕ МИНУТЫ')
screenshot('live','Старт: ARP LIVE','После интро открывается LIVE с GRID C. Для клавиш выбран LEAD 1 VIBRATO. Громкость регулируется ручкой MASTER устройства.')
heading('Выбрать звук')
table([('SEQ','Открыть окно PRESETS. Повторное нажатие закрывает его.'),('SELECT / ALGORITHM / K4','Выбрать строку. На папке GLO открывает её, на пресете выбирает звук и закрывает окно.'),('EDIT на пресете','Раскрыть phrase motif, инструменты и таблицы. Через атрибут можно войти в редактор.'),('PRESETS','Быстро листать звуки. В LIVE доступны лиды.')])
heading('Записать первую фразу')
text('Нажмите HOME для SONG. На пустой ячейке нажмите GLO, затем OCT+ + GLO для входа в CHAIN. Создайте ссылку на фразу через GLO и ещё раз войдите сочетанием OCT+ + GLO.')
text('Нажмите REC. При остановленном транспорте вводите ноты клавишами. Для записи в темпе нажмите REC, затем PLAY: прозвучат четыре щелчка, после них начнётся запись.')
note('Сохранение выполняется вручную. HOME + SAVE открывает SAVE/LOAD. Выберите + NEW PROJECT, нажмите SAVE, введите имя и подтвердите SAVE.')
section('Панель и навигация','02 / КНОПКИ И РУЧКИ')
text('Маленькая батарея рядом с заголовками SONG, CHAIN, PHRASE, ARP и SCALE LEAD показывает приблизительный заряд сплошным заполнением. Это не точный процент и не индикатор зарядки. В браузере без данных батареи значок скрыт.',small)
table([('HOME','SONG, основное окно аранжировки.'),('FX','PROJECT / настройки. Вход сразу на TEMPO.'),('SEQ','Открыть или закрыть PRESETS.'),('ARP','Включить блок арпеджио и переключать его вкладки: LIVE, SCALE ARP, ARP.PRES, затем закрыть окно.'),('ENV','Открыть или закрыть ADSR. Огибающая продолжает действовать после выхода.'),('LFO','Открыть или закрыть SCALE LEAD.'),('OCT+ + GLO / OCT- + GLO','Войти в ячейку (вперёд) / вернуться в исходный объект.'),('ALGORITHM / K4','В SONG, CHAIN, PHRASE и TABLE: столбец / строка.'),('SELECT','Прокрутка SONG, PHRASE, TABLE. В CHAIN изменяет значение.'),('K1 / K2 / K3','Редактирование содержимого выбранной ячейки.'),('HOME + SAVE','SAVE/LOAD проектов.'),('HOME + PLAY','Остановка и сброс звучащих нот.')],headers=['Управление','Действие'])
text('Сочетание выполняется удержанием первой кнопки и нажатием второй. Двойной клик означает два быстрых нажатия одной кнопки. Сочетания с OCT не меняют октаву клавиатуры.',small)
section('Как устроен трек','03 / SONG → CHAIN → PHRASE')
screenshot('song','Пять параллельных дорожек','PU1, PU2, WAV, NOI и UNI. В SONG каждая ячейка ссылается на CHAIN. Все занятые ячейки стартовой строки звучат параллельно.')
table([('SONG','Строки аранжировки и ссылки на цепочки.'),('CHAIN','До 16 ссылок на фразы и транспонирование TSP.'),('PHRASE','16 строк: NOTE, INSTR и CMD.'),('INSTR','Тип звука, громкость, огибающая и ссылка на TABLE.'),('TABLE','Последовательность изменений громкости, высоты и команд.')])
text('Числа объектов записаны в шестнадцатеричной системе: после 09 идут 0A, 0B … 0F, затем 10. Доступны 128 CHAIN с номерами 00..7F, 64 PHRASE, 32 инструмента и 32 таблицы.')
heading('Один номер означает один объект')
text('Если две ячейки используют одну PHRASE, правка нот видна в обеих. Для независимой версии сделайте копию двойным GLO. При копировании CHAIN и PHRASE инструменты и таблицы остаются общими.')
note('PLAY в SONG начинает с выбранной строки. Содержимое предыдущих строк не подхватывается: пустая параллельная ячейка в стартовой строке остаётся без звука.')
section('Редактировать и копировать','04 / ЯЧЕЙКИ, ВЫДЕЛЕНИЕ, DEEP')
table([('GLO на пустой ссылке','Вставить последнее использованное значение. Если шаблона нет, создать начальный объект.'),('GLO, GLO на ссылке','Сделать независимую копию. Новый номер запоминается для следующей вставки.'),('EDIT, EDIT','Очистить ячейку. На NOTE удаляются нота и её ссылка INSTR.'),('SEL: нажать и отпустить','Включить выделение. SEL мигает. Меняйте границы K4 / ALGORITHM.'),('ENV в выделении','Скопировать контент.'),('LFO в выделении','Вырезать контент.'),('EDIT в выделении','Удалить выбранный контент.'),('FX в выделении','Глубоко скопировать цепочки и фразы.'),('SAVE с буфером','Вставить один раз и освободить буфер.'),('OCT+ + SAVE','Вставить, сохранив буфер для повторной вставки.')],headers=['Действие','Результат'])
heading('Что именно становится независимым')
text('<b>SONG:</b> CHAIN и его PHRASE. <b>CHAIN:</b> PHRASE. <b>INSTR из PHRASE:</b> новый инструмент с общей TABLE. <b>TABLE из INSTR:</b> новая таблица.')
text('Удаление ссылки не выполняет PURGE (глубокое удаление контента). Сам объект остаётся в памяти и может быть выбран снова по номеру. Undo/redo нет. PURGE в настройках освобождает неиспользуемые объекты.',small)
section('Записывать в темпе','05 / REC, PLAY И МЕТРОНОМ')
screenshot('phrase','PHRASE: одна строка, одно событие','NOTE задаёт ноту, INSTR ссылается на инструмент, CMD меняет его поведение. В пустой строке нельзя отдельно вставить номер INSTR без ноты.')
heading('Два способа ввода')
text('<b>REC без PLAY:</b> пошаговая запись с клавиатуры. <b>REC, затем PLAY:</b> четыре щелчка в темпе проекта, затем запись во время воспроизведения. Метроном продолжает тикать всю запись.')
text('В CHAIN запись с пустой ссылки создаёт PHRASE автоматически. Когда она заканчивается, создаётся следующая, пока в цепочке есть место. В SONG запись может продолжаться в следующих фразах и цепочках.')
text('Для обычного прослушивания включите METRONOME в PROJECT сразу после TEMPO. При записи и отсчёте щелчок работает независимо от этой настройки.')
heading('Клавиши и ручной ввод GLO')
text('Клавиатура играет выбранный звук. Первое ручное создание ноты через GLO использует инструмент дорожки: PULSE для PU1/PU2/UNI, WAVE для WAV, NOISE для NOI. После записи с клавиатуры GLO подхватывает записанный инструмент.')
note('Ударный one-shot записывается одним событием. Следующие строки не стираются. ARP-пресет с мотивом записывает свой нотный паттерн.')
section('Настроить инструмент','06 / INSTR И ADSR')
screenshot('instr','Редактируемый звук всегда под рукой','В INSTR клавиатура играет именно инструмент, который открыт. Явное изменение номера INSTR во PHRASE также выбирает его для клавиш.')
table([('SELECT / ALGORITHM','Выбрать строку INSTR.'),('Один параметр','Любая из K1, K2, K3, K4 меняет значение.'),('Два параметра','K3 меняет левый, K4 правый. В строке ENV четыре ручки отвечают четырём стадиям.'),('TYPE / VOLUME','Тип синтеза и громкость инструмента.'),('TABLE','TICK / STEP и номер. -- означает, что таблица не прикреплена.'),('TEST PHRASE + GLO','Открыть тестовую фразу этого инструмента.')])
heading('Огибающая')
text('<b>K1 Attack</b> задаёт нарастание. <b>K2 Decay</b> задаёт спад к <b>K3 Sustain</b>. <b>K4 Release</b> задаёт затухание после отпускания. A/D/R отображаются во времени, Sustain задаётся ступенчато.')
text('При отпускании LIVE-аккорда арпеджио продолжает перебирать ноты и затухать в течение Release. TEST PHRASE можно оставить в петле, вернуться OCT- + GLO в INSTR и менять звук во время игры.')
text('Если из ADSR открыть SCALE, ARP или PRESETS, ADSR закрывается; после закрытия нового окна возврат идёт в SONG.',small)
section('Таблицы и волны','07 / TABLE, SYNTH И W')
heading('Что такое TABLE и зачем она нужна')
text('TABLE - это последовательность из 16 строк, которая меняет звук инструмента. VOL управляет громкостью, TSP сдвигает высоту в полутонах, а две колонки CMD задают эффекты. Например, таблица может менять тембр, создавать пульсацию громкости или перебрасывать звук между левым и правым каналами. Прикрепите её к инструменту, выбрав номер в строке TABLE окна INSTR.')
text('<b>TICK:</b> таблица проигрывается автоматически во время звучания ноты. Подходит для изменений внутри одной удерживаемой ноты, например последовательного переключения ширины импульса командой W.')
text('<b>STEP:</b> таблица продвигается при новом запуске ноты тем же инструментом. Пока нота удерживается, автоматического перехода к следующей строке нет. Так можно задать разный тембр или транспонирование для последовательных нот.')
text('Для повторяющегося эффекта используйте видимые команды перехода H. В заводских MORZE и PULSE LR цикл задан в TABLE. H00 возвращает таблицу к началу; HFF останавливает транспорт.')
heading('Команда W на PULSE')
text('W выбирает одну из четырёх ширин импульса: 12,5%, 25%, 50% и 75%. В PHRASE и TABLE показан рисунок формы, а K2/K3 перебирают четыре положения. Последовательность разных W создаёт изменение тембра по шагам.')
table([('Шаги 0..7','W: 75% → 50% → 25% → 12,5% → 25% → 50% → 75% → 50%'),('Важно','На WAVE и KIT у W другая задача. Числовые параметры там сохраняются; это не четыре ширины PULSE.')])
heading('SYNTH и KIT')
text('В SYNTH выделяется сразу пара полей: K3 меняет START, K4 END. Настройки определяют форму и её изменение внутри волнового синтеза.')
text('Два встроенных KIT: 808 (15 ударов) и 909 (11 ударов), 4-bit mono. Один KIT используется на инструмент. Нажатия клавиш циклически повторяют список семплов банка. Во PHRASE для KIT отображается название удара. KICK 1 BASE рассчитан на низкий регистр.')
note('NOISE использует правила высоты и SHAPE/S версии LSDJ 3.8.7. Команда S меняет характер шумового звука. Результат других команд зависит от типа канала.')
section('Команды: краткий справочник','08 / БУКВА И ДВЕ HEX-ЦИФРЫ')
text('K1 выбирает букву, K2 старшую цифру, K3 младшую. На пустой CMD первое вращение вставляет последнюю выбранную команду с 00. Действие команды зависит от типа инструмента и места: PHRASE или TABLE.',small)
table([('A','Выбор таблицы.'),('B','Вероятность ноты в PHRASE; условный переход в TABLE.'),('C','Трёхзвучный арпеджио. C00 сбрасывает его.'),('D','Задержка ноты в PHRASE.'),('E','Громкость/огибающая канала; отличается от нашего ADSR.'),('F','Сдвиг волнового кадра WAVE или окна KIT.'),('H','Переход/цикл. HFF останавливает транспорт.'),('K','Отключение звука через заданное время.'),('L','Переход высоты/legato; у KIT другое поведение.'),('M','Левая и правая громкость мастера.'),('O','Направление в левый/правый выход.'),('P','Изменение высоты во времени.'),('R','Повторный запуск звука.'),('S','Sweep для PULSE, изменение SHAPE для NOISE, окна KIT.'),('T','Темп: 28..FF = 40..255 BPM; 00..27 = 256..295 BPM.'),('V','Вибрато. Для KIT применяется к его параметрам.'),('W','PULSE: ширина импульса. WAVE/KIT: движение волны/окна.'),('Z','Случайное изменение параметров предыдущей команды.')],widths=[55,WIDTH-55],headers=['CMD','Назначение'])
text('G убрана. Ритмическое смещение задаётся одним SWING на весь проект. Не все команды действуют на NOISE, а аппаратно точная эмуляция Game Boy не заявляется.',small)
section('Три режима ARP','09 / LIVE, SCALE ARP, ARP.PRES')
screenshot('live','LIVE: аккорд с клавиатуры','Зажмите две или три ноты одновременно. При GRID C они быстро чередуются, создавая эффект команды C. PRESETS меняет лид, K2 выбирает GRID, K3 число октав. LIVE работает и после выхода из окна.')
table([('LIVE','GRID: 1/4, 1/8, 1/16 или C. SEL переключает SUSTAIN, удерживающий введённые ноты.'),('SCALE ARP','Арпеджио на ступенях выбранной тональности. K1 тон, K2 MAJ/MIN, K3 GRID, K4 регистр.'),('ARP.PRES','Список ARP-пресетов. EDIT раскрывает содержимое, GLO выбирает звук и закрывает окно.')])
text('Одиночные нажатия ARP проходят LIVE → SCALE ARP → ARP.PRES → закрыть. Двойной ARP из SONG, CHAIN или PHRASE выключает арпеджио и возвращает предыдущий лид. Ещё один двойной клик восстанавливает последний ARP без открытия окна.')
text('ARP ярко светится, пока арпеджио активно. Release в ENV относится ко всему отпущенному LIVE-аккорду. REC и REC + PLAY записывают LIVE так же, как игру в других режимах.')
note('SUSTAIN удерживает ноты для перебора, а Release задаёт затухание после отпускания. Это разные функции. SEL + K2 меняет лимит запоминаемых нот.')
section('Играть в тональности','10 / SCALE LEAD И SCALE ARP')
heading('SCALE LEAD через LFO')
text('Нажмите LFO. В первом поле по умолчанию OFF. Выберите тон, затем MAJ/MIN и лад. Подходящие ноты подсвечиваются, остальные не звучат и не записываются. Нажмите LFO снова, чтобы закрыть окно.')
table([('K1','OFF или основной тон C..B.'),('K2','MAJ / MIN.'),('SELECT / ALGORITHM / K3 / K4','Лад.'),('Двойной LFO','Выключить или восстановить последнюю выбранную тональность.'),('LFO ярко светится','Фильтр тональности активен.')])
heading('Порядок ладов')
text('NATURAL → HARMONIC → MELODIC → BLUES → PHRYGIAN. Блюзовая гамма находится сразу после гармонического и мелодического вариантов.')
heading('SCALE ARP')
text('SCALE ARP строит арпеджио, SCALE LEAD фильтрует отдельные ноты вашей игры. Это независимые настройки. В SCALE ARP SELECT выбирает лад, ALGORITHM выбирает вариант JAZZ. Начальные варианты: C major и C harmonic minor; Release 576 мс.')
text('Команда C в таблице сама создаёт быстрый перебор высот. SCALE ARP тоже строит арпеджио: если оставить оба механизма, команда C дополнительно изменит ноты, выбранные SCALE ARP. Поэтому перед включением режима прошивка проверяет таблицу инструмента и связанные с ней таблицы и предлагает убрать из них C.')
text('OCT- удаляет только команды C и включает SCALE ARP. VOL, TSP и остальные команды сохраняются; общие таблицы при необходимости копируются, чтобы не менять другие инструменты. OCT+ отменяет действие без изменений. Правка действует в текущем проекте или редактируемом пресете; запись в сохранённый файл выполняется отдельно.')
note('Подсветка доступных нот видна и в других окнах, включая ENV. Параметры SCALE и TEST относятся к текущей сессии; записанные ноты сохраняются вместе с проектом.')
section('Сохранять и управлять памятью','11 / ПРОЕКТЫ И ПРЕСЕТЫ')
screenshot('files','SAVE/LOAD проектов','HOME + SAVE открывает список. SELECT, ALGORITHM или K4 выбирает строку. Пустая строка называется + NEW PROJECT.')
table([('SAVE','Открыть пустое поле имени, затем SAVE записать проект.'),('EDIT','Загрузить выбранный сохранённый проект.'),('ENV','Переименовать сохранённый проект.'),('LFO','Удалить сохранённый проект после подтверждения.'),('Ввод имени','SELECT / ALGORITHM: курсор. K1..K4: символ. EDIT: Backspace. FX: отмена.')])
heading('SAVE с пустым буфером в редакторах')
text('В INSTR сохраняется инструмент с его TABLE без фразы. Во PHRASE сохраняется мотив с инструментами и таблицами. В CHAIN берётся фраза под курсором. Выберите галочками состав, NEXT, папку, имя и подтвердите.')
text('В PRESETS SEL переименовывает выбранный пресет и сразу сохраняет имя. RESET PRESETS позволяет вернуть один или все заводские пресеты; пользовательские пресеты не сбрасываются.')
note('Удалённые ссылки сохраняют объекты до PURGE. PURGE SEQ освобождает неиспользуемые цепочки/фразы; PURGE INSTR отдельно освобождает инструменты/таблицы. Автосейва нет.')
section('Темп, микшер и синхронизация','12 / PROJECT И MIDI')
screenshot('settings','Быстрый доступ к темпу','Нажатие FX открывает PROJECT с выбранной TEMPO. ALGORITHM выбирает строку, SELECT прокручивает страницу, K3/K4 меняют значение.')
table([('TEMPO / SWING','Темп и единое смещение ритма проекта.'),('METRONOME','Щелчок во время обычного PLAY. При записи включён всегда.'),('MIXER: SELECT','Выбрать дорожку.'),('MIXER: ALGORITHM, K1, K2, K3, K4','Громкости PU1, PU2, WAV, NOI, UNI соответственно.'),('SYNC','INTERNAL, AUTO, MIDI IN или USB MIDI.'),('MIDI CHANNEL / BEATS/BAR','Канал OMNI или 1..16 и количество долей в такте.')])
text('Принимаются Clock, Start, Continue, Stop и Song Position Pointer. Для правильной сильной доли нужен транспорт и позиция, а также размер проекта. Один MIDI Clock сообщает скорость импульсов, но не номер доли.')
text('USB DEVICE используется с компьютером, USB HOST с USB MIDI-клавиатурой при подходящем питании/хабе. Компьютерная USB HID-клавиатура и TRS MIDI-out не реализованы.',small)
section('Под рукой во время игры','13 / БЫСТРАЯ ШПАРГАЛКА')
table([('OCT+ + GLO / OCT- + GLO','Войти в ячейку (вперёд) / вернуться назад.'),('EDIT + OCT- / OCT+','В PHRASE: предыдущая/следующая фраза текущего CHAIN. В CHAIN: предыдущая/следующая цепочка в SONG.'),('SEQ + OCT- / OCT+','В PHRASE/CHAIN: соседняя дорожка. В INSTR: предыдущий/следующий используемый номер инструмента. В TABLE: соседний номер таблицы.'),('SEL → ENV / LFO / EDIT / FX','Выделить → копировать / вырезать / удалить / DEEP-клон.'),('SAVE / OCT+ + SAVE','Вставить один раз / оставить буфер для повтора.'),('ENV / LFO / ARP / SEQ','Огибающая / SCALE LEAD / арпеджио / пресеты.'),('HOME + SAVE','Сохранение и загрузка проекта.')],headers=['Сочетание','Для чего'])
heading('Если что-то не звучит или память заполнена')
text('<b>Нет звука:</b> проверьте MASTER, MIXER, VOLUME инструмента, выбранный тип, октаву и фильтр SCALE. KICK 1 BASE нужен низкий регистр. В KIT клавиши перебирают звуки циклически.')
text('<b>NO FREE SPACE:</b> это может быть лимит инструментов, фраз или таблиц, а не число видимых ячеек SONG. Сначала сохраните проект, затем освободите ненужные объекты через PURGE.')
text('<b>Изменился другой паттерн:</b> вероятно, используется общий номер. Сделайте независимую копию GLO, GLO. Для отдельной TABLE клонируйте её в INSTR.')
text('<b>В браузере:</b> нажмите SWITCH ON. Ручки вращаются перетаскиванием; колесо мыши и стрелки дают точную настройку. Для сочетаний используйте замки кнопок. Проекты сохраняются кнопкой SAVE внутри инструмента и остаются в этом браузере.')
text('Руководство для CHIPTRACK r45, 02.12.2026. Автор инструмента и пресетов LEAD/ARP/NOISE: Serëja. Экранные изображения получены из рабочего C-рендера. Полная аппаратная эмуляция Game Boy не заявляется.',small)

def page(c,doc):
 c.saveState();c.setFillColor(P);c.rect(0,0,W,H,fill=1,stroke=0)
 if doc.page==1:
  c.setFillColor(A);c.rect(0,0,W,H,fill=1,stroke=0);c.setFillColor(D);c.setFont('CTB',15);c.drawString(40,H-66,f'SERËJA / M-VAVE FM-1 / {tag}');c.setFont('CTB',63);c.drawString(36,H-155,'CHIPTRACK');c.setFont('CT',27);c.drawString(40,H-205,'Играй. Записывай. Меняй звук.');c.setFont('CT',15);c.drawString(40,H-242,'Руководство по прошивке');c.drawString(40,H-264,'AMBER / GRAY');c.setFillColor(G);c.roundRect(128,205,340,340,18,fill=1,stroke=0);c.drawImage(str(screens/'presets.png'),148,225,300,300,mask='auto');c.setFont('CTB',17);c.setFillColor(D);c.drawString(40,132,'Одна нота - начало трека.');c.setFont('CT',11);c.drawString(40,105,'SONG / CHAIN / PHRASE / INSTR / TABLE');c.drawString(40,58,'2 декабря 2026 · Русская версия · 14 страниц')
 else:
  c.setFillColor(A);c.rect(0,H-44,W,44,fill=1,stroke=0);c.setFillColor(D);c.setFont('CTB',13);c.drawString(40,H-28,'CHIPTRACK');c.setFont('CT',10);c.drawRightString(W-40,H-28,f'Serëja / {tag} / AMBER / GRAY');c.setStrokeColor(HexColor('#CDBB94'));c.line(40,44,W-40,44);c.setFont('CT',9);c.setFillColor(B);c.drawString(40,28,'Руководство по прошивке');c.drawRightString(W-40,28,f'{doc.page:02d} / 14')
 c.restoreState()
path=out/'CHIPTRACK-Guide-RU.pdf';doc=SimpleDocTemplate(str(path),pagesize=(W,H),leftMargin=40,rightMargin=40,topMargin=68,bottomMargin=58,title=f'CHIPTRACK {tag} | Руководство',author='Serëja',subject='Управление и рабочий процесс CHIPTRACK для FM1')
doc.build(story,onFirstPage=page,onLaterPages=page);shutil.copy2(path,site/'downloads'/path.name)
print(path)
