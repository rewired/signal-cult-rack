#pragma once
#include <future>
#include <set>
#include "text_cue.hpp"

namespace video {
using TextDoc=typography::Document;
using TextFace=typography::Face;

struct TextCatalog {
	std::vector<TextFace> faces;
	std::vector<std::string> files;
	std::set<std::string> favorites;
	std::future<std::vector<TextFace>> job;
	std::string project;
	uint64_t version=1;
	bool refresh=true;
	double check=0;
	static auto prefs() { return std::filesystem::u8path(asset::user("SignalCult-Text.txt")); }
	void save() {
		std::ofstream out(prefs());
		for (auto& f:files) out<<"+"<<f<<"\n";
		for (auto& id:favorites) out<<"*"<<id<<"\n";
	}
	TextCatalog() {
		for (auto path:{"res/brand/Oxanium-SemiBold.ttf","res/fonts/OxaniumVariable.ttf"}) {
			auto bundled=typography::inspect(asset::plugin(pluginInstance,path),"Bundled");
			if (!bundled.empty()) faces.push_back(bundled.front());
		}
		std::ifstream in(prefs());
		std::string line;
		while (std::getline(in,line)) {
			if (line.size()<2) continue;
			if (line[0]=='+') files.push_back(line.substr(1));
			if (line[0]=='*') favorites.insert(line.substr(1));
		}
	}
	void poll(bool wait=false) {
		double now=APP->window->getFrameTime();
		if (refresh || now>=check || wait) {
			auto next=projectStorage().layout().project.u8string();
			refresh|=next!=project;
			project=next;
			check=now+1;
		}
		do {
			if (job.valid()) {
				if (!wait && job.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
				try {
					auto result=job.get();
					while (!faces.empty() && faces.back().origin!="Bundled") faces.pop_back();
					for (auto& f:result) faces.push_back(std::move(f));
					++version;
				} catch (const std::exception& e) { WARN("Font scan failed %s",e.what()); }
			}
			if (!refresh) break;
			refresh=false;
			job=std::async(std::launch::async,typography::discover,project,files);
		} while (wait);
	}
	const TextFace* find(const std::string& id) const {
		for (auto& f:faces) if (id.empty() || f.id==id) return &f;
		return nullptr;
	}
};
// Own the worker through UI objects. Joining a live worker in a DLL static
// destructor can deadlock against the Windows loader lock during Rack shutdown.
inline std::shared_ptr<TextCatalog> acquireTextCatalog() {
	static std::weak_ptr<TextCatalog> weak;
	auto catalog=weak.lock();
	if (!catalog) weak=catalog=std::make_shared<TextCatalog>();
	return catalog;
}

struct VectorText : VectorControls<8> {
	TextDoc doc;
	uint64_t revision=1;
	VectorText():VectorControls({{{"Size",1,200,18},{"Tracking",-.5f,2,0},{"Leading",0,3,1.15f},
		{"Reveal",0,100,100},{"Offset",0,100,0},{"Axis A",0,100,50},{"Axis B",0,100,50},
		{"Axis C",0,100,50}}},false,false,false) {
		for (int i=0;i<8;++i) paramQuantities[i]->unit=(i==1 || i==2)?" em":"%";
	}
	void onReset(const ResetEvent& e) override {
		VectorControls::onReset(e);
		set(TextDoc{});
	}
	void set(const TextDoc& next) {
		doc=next;
		++revision;
		++*takeRevision;
	}
	void edit(TextDoc next) {
		auto before=doc;
		set(next);
		sc::pushPropertyAction<VectorText,TextDoc>(this,"edit vector text",before,next,
			[](VectorText* m,const TextDoc& d){m->set(d);});
	}
	json_t* dataToJson() override {
		auto data=sc::ModuleBase::dataToJson();
		json_object_set_new(data,"text",json_string(doc.text.c_str()));
		json_object_set_new(data,"font",json_string(doc.font.c_str()));
		json_object_set_new(data,"faceName",json_string(doc.name.c_str()));
		json_object_set_new(data,"groupBy",json_integer(doc.group));
		json_object_set_new(data,"align",json_integer(doc.horizontal));
		json_object_set_new(data,"vertical",json_integer(doc.vertical));
		json_object_set_new(data,"reflow",json_boolean(doc.reflow));
		auto axes=json_array();
		for (auto& tag:doc.tags) json_array_append_new(axes,json_string(tag.c_str()));
		json_object_set_new(data,"axes",axes);
		return data;
	}
	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		TextDoc d;
		auto read=[](json_t* v,std::string& s,size_t limit){
			if (json_is_string(v) && json_string_length(v)<=limit) s=json_string_value(v);
		};
		read(json_object_get(data,"text"),d.text,16384);
		read(json_object_get(data,"font"),d.font,128);
		read(json_object_get(data,"faceName"),d.name,256);
		auto number=[&](const char* key,int hi,int& n){
			auto v=json_object_get(data,key);
			if (json_is_integer(v)) n=std::clamp(int(json_integer_value(v)),0,hi);
		};
		number("groupBy",3,d.group);
		number("align",2,d.horizontal);
		number("vertical",2,d.vertical);
		d.reflow=json_is_true(json_object_get(data,"reflow"));
		for (int i=0;i<3;++i) read(json_array_get(json_object_get(data,"axes"),i),d.tags[i],4);
		set(d);
	}
};

inline Choice* textButton(widget::Widget* parent,math::Rect rect,std::function<std::string()> label,
	std::function<void()> action,bool menu=false) {
	auto* b=new Choice;
	b->box=rect;
	b->label=std::move(label);
	b->open=std::move(action);
	b->menuIndicator=menu;
	parent->addChild(b);
	return b;
}

// Scroll positions are expressed in rows. Keep the handle usable with large catalogs.
struct TextScrollBar : widget::OpaqueWidget {
	int first=0,count=0,capacity=1;
	float dragTop=0;
	bool dragging=false;
	std::function<void(int)> jump;

	int limit() const { return std::max(0,count-capacity); }
	float length() const {
		return limit() ? std::min(box.size.y,std::max(26.f,box.size.y*capacity/count)) : box.size.y;
	}
	float top() const { return limit() ? (box.size.y-length())*first/limit() : 0; }
	void draw(const DrawArgs& args) override {
		auto vg=args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg,0,0,box.size.x,box.size.y,5);
		nvgFillColor(vg,rgb(0x141416));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg,2,top()+1,box.size.x-4,length()-2,4);
		nvgFillColor(vg,dragging?brandRed(true):rgb(limit()?0xbebec4:0x505054));
		nvgFill(vg);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.button!=GLFW_MOUSE_BUTTON_LEFT || e.action!=GLFW_PRESS) return;
		e.consume(this);
		if (!limit()) return;
		dragTop=top();
		dragging=e.pos.y>=dragTop && e.pos.y<=dragTop+length();
		if (!dragging) jump(first+(e.pos.y<dragTop?-capacity:capacity));
	}
	void onDragMove(const DragMoveEvent& e) override {
		const float span=box.size.y-length();
		if (!dragging || span<=0) return;
		dragTop=std::clamp(dragTop+e.mouseDelta.y/getAbsoluteZoom(),0.f,span);
		jump(int(std::round(dragTop*limit()/span)));
	}
	void onDragEnd(const DragEndEvent&) override {dragging=false;}
};

// The editor and browser operate on a copy until Apply. The module may be
// removed or restored by history while a dialog is open.
struct TextOverlay : ui::MenuOverlay {
	struct Card : widget::OpaqueWidget {
		std::function<bool(const HoverScrollEvent&)> scroll;
		void onHoverScroll(const HoverScrollEvent& e) override {
			if (scroll && scroll(e)) e.consume(this);
			else OpaqueWidget::onHoverScroll(e);
		}
		void draw(const DrawArgs& args) override {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg,0,0,box.size.x,box.size.y,6);
			nvgFillColor(args.vg,rgb(0x28282a));
			nvgFill(args.vg);
			OpaqueWidget::draw(args);
		}
	};
	widget::ZoomWidget* viewport=new widget::ZoomWidget;
	Card* card=new Card;
	ui::TextField* field;
	bool focus=true;
	Choice* cancel=nullptr;
	TextScrollBar* bar=new TextScrollBar;
	explicit TextOverlay(float h,ui::TextField* input=new ui::TextField):field(input) {
		card->box.size={560,h};
		addChild(viewport);
		viewport->addChild(card);
		card->addChild(field);
		card->addChild(bar);
		cancel=textButton(card,{{12,h-36},{85,24}},[]{return "Cancel";},[this]{requestDelete();});
	}
	virtual void arrange(float width,float height)=0;
	void fit(math::Vec available) {
		if (available.x<=0 || available.y<=0) return;
		// Cap the size of controls independently of the dialog. Spare space
		// belongs to the text area, preview column and additional list rows.
		float zoom=std::clamp(available.x/1024.f,1.4f,2.f);
		zoom=std::min({zoom,available.x*.94f/560,available.y*.92f/250});
		float w=std::floor(available.x*.94f/zoom+.001f);
		float h=std::floor(available.y*.92f/zoom+.001f);
		viewport->setZoom(zoom);
		card->box.size={w,h};
		viewport->box.size=card->box.size.mult(zoom);
		viewport->box.pos=available.minus(viewport->box.size).mult(.5f).round();
		cancel->box.pos={12,h-36};
		arrange(w,h);
	}
	void step() override {
		ui::MenuOverlay::step();
		fit(box.size);
		if (focus) {APP->event->setSelectedWidget(field);focus=false;}
	}
};

inline std::string textFile(bool font) {
	auto filters=osdialog_filters_parse(font?"Fonts:ttf,otf,ttc,otc":"Text:txt");
	char* file=osdialog_file(OSDIALOG_OPEN,nullptr,nullptr,filters);
	osdialog_filters_free(filters);
	std::string result=file?file:"";
	std::free(file);
	return result;
}
// Keep Rack's keyboard, clipboard and selection behavior. Lay out visual
// rows independently so wrapping never inserts line breaks into the patch.
struct EditorField : ui::TextField {
	struct Line {int start,end;};
	std::vector<Line> lines;
	TextScrollBar* bar=nullptr;
	static constexpr float pitch=19;
	int lastCursor=-1;
	float lastWidth=0;
	std::string previous;
	std::vector<std::vector<std::pair<float,int>>> stops;
	void scroll(int first) {
		bar->first=std::clamp(first,0,bar->limit());
	}
	void reflow(NVGcontext* vg) {
		lines.clear();
		const char* base=text.c_str();
		const int size=int(text.size());
		for (int pos=0;pos<=size;) {
			auto nl=text.find('\n',pos);
			int end=nl==text.npos?size:int(nl);
			if (pos==end) lines.push_back({pos,pos});
			while (pos<end) {
				NVGtextRow row;
				int next=end;
				if (nvgTextBreakLines(vg,base+pos,base+end,box.size.x-20,&row,1) && row.next>base+pos)
					next=int(row.next-base);
				lines.push_back({pos,next});
				pos=next;
			}
			pos=end+1;
		}
		previous=text;
		lastWidth=box.size.x;
	}
	int getTextPosition(math::Vec pos) override {
		if (stops.empty()) return 0;
		const int index=std::clamp(int((pos.y-6)/pitch),0,int(stops.size())-1);
		const auto& row=stops[index];
		for (size_t i=1;i<row.size();++i)
			if (pos.x<(row[i-1].first+row[i].first)*.5f) return row[i-1].second;
		return row.back().second;
	}
	void draw(const DrawArgs& args) override {
		auto vg=args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg,0,0,box.size.x,box.size.y);
		nvgBeginPath(vg);
		nvgRoundedRect(vg,0,0,box.size.x,box.size.y,4);
		nvgFillColor(vg,rgb(0x151517));
		nvgFill(vg);
		nvgFontFaceId(vg,APP->window->uiFont->handle);
		nvgFontSize(vg,14);
		nvgTextLetterSpacing(vg,0);
		nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
		bool changed=lines.empty() || previous!=text || lastWidth!=box.size.x;
		if (changed) reflow(vg);
		bar->count=int(lines.size());
		int capacity=std::max(1,int((box.size.y-12)/pitch));
		int active=int(std::upper_bound(lines.begin(),lines.end(),cursor,
			[](int c,const Line& l){return c<l.start;})-lines.begin())-1;
		if (changed || cursor!=lastCursor || bar->capacity!=capacity) {
			bar->capacity=capacity;
			scroll(std::clamp(bar->first,active-capacity+1,active));
			lastCursor=cursor;
		}
		stops.clear();
		const char* base=text.c_str();
		auto fill=[&](float x,float y,float width,NVGcolor color){
			nvgBeginPath(vg);
			nvgRect(vg,x,y,width,pitch);
			nvgFillColor(vg,color);
			nvgFill(vg);
		};
		for (int i=bar->first;i<std::min(bar->count,bar->first+capacity);++i) {
			auto line=lines[i];
			float y=6+(i-bar->first)*pitch;
			auto x=[&](int pos){
				pos=std::clamp(pos,line.start,line.end);
				return 9.f+nvgTextBounds(vg,0,0,base+line.start,base+pos,nullptr);
			};
			auto& row=stops.emplace_back();
			std::vector<NVGglyphPosition> glyphs(line.end-line.start+1);
			int n=nvgTextGlyphPositions(vg,9,0,base+line.start,base+line.end,glyphs.data(),int(glyphs.size()));
			for (int j=0;j<n;++j) row.emplace_back(glyphs[j].x,int(glyphs[j].str-base));
			row.emplace_back(x(line.end),line.end);
			if (selection!=cursor) {
				float a=x(std::min(cursor,selection)),b=x(std::max(cursor,selection));
				if (b>a) fill(a,y,b-a,rgb(0x793342));
			}
			nvgFillColor(vg,rgb(0xeeeeee));
			if (line.start<line.end) nvgText(vg,9,y+pitch*.5f,base+line.start,base+line.end);
			if (i==active && APP->event->getSelectedWidget()==this) fill(x(cursor),y,1.3f,brandRed(true));
		}
		nvgRestore(vg);
	}
};

struct TextEditor : TextOverlay {
	std::string status="Import UTF-8";
	Choice *importButton=nullptr,*applyButton=nullptr;
	float wheel=0;
	void arrange(float w,float h) override {
		field->box={{12,12},{w-44,h-60}};
		bar->box={{w-26,12},{14,h-60}};
		importButton->box.pos={105,h-36};
		applyButton->box.pos={w-210,h-36};
	}
	explicit TextEditor(VectorText* m):TextOverlay(320,new EditorField) {
		auto editor=static_cast<EditorField*>(field);
		editor->bar=bar;
		bar->jump=[editor](int row){editor->scroll(row);};
		card->scroll=[this,editor](const HoverScrollEvent& e){
			if (e.pos.y>bar->box.pos.y+bar->box.size.y || !e.scrollDelta.y) return false;
			wheel+=e.scrollDelta.y;
			int delta=int(wheel/EditorField::pitch);
			wheel-=delta*EditorField::pitch;
			editor->scroll(bar->first-delta);
			return true;
		};
		field->multiline=true;
		field->box={{12,12},{536,260}};
		field->setText(m->doc.text);
		importButton=textButton(card,{{105,284},{230,24}},[this]{return status;},[this]{
			auto path=textFile(false);
			if (path.empty()) return;
			std::ifstream f(std::filesystem::u8path(path),std::ios::binary);
			char data[16385];
			f.read(data,sizeof(data));
			std::string s(data,size_t(f.gcount()));
			if (s.compare(0,3,"\xef\xbb\xbf")==0) s.erase(0,3);
			auto valid=json_stringn(s.data(),s.size());
			if (!valid || s.size()>16384 || s.find('\0')!=s.npos || f.bad() || !f.is_open())
				status="Use UTF-8, max 16 KiB";
			else {
				s.erase(std::remove(s.begin(),s.end(),'\r'),s.end());
				field->setText(s);
				status="Import UTF-8";
			}
			json_decref(valid);
		});
		applyButton=textButton(card,{{350,284},{198,24}},[this]{return field->text.size()>16384?"Too long (16 KiB)":"Apply text";},
			[this,id=m->id]{
				if (field->text.size()>16384) return;
				if (auto t=sc::findModule<VectorText>(id)) {
					auto d=t->doc;
					d.text=field->text;
					if (d.text!=t->doc.text) t->edit(d);
				}
				requestDelete();
			});
	}
};

struct FontSampleData {
	std::string key,title,origin;
	typography::Layout layout;
	float scale=30,offsetX=0,offsetY=16;
	std::vector<scv::Vec> points;
	void update(const TextFace& f,std::string sample) {
		sample=sample.substr(0,sample.find('\n'));
		if (sample.empty()) sample="Signal Cult";
		if (sample.size()>60) {
			size_t k=60;
			while (k && (sample[k]&0xc0)==0x80) --k;
			sample.resize(k);
		}
		title=f.name;
		origin=f.origin+(f.axes.empty()?"":"   /   Variable");
		if (key==f.id+" "+sample) return;
		key=f.id+" "+sample;
		points.clear();
		try {
			TextDoc d;
			d.text=sample;
			d.horizontal=0;
			typography::Settings s;
			s.size=.5;
			auto scene=layout.make(f,d,s);
			auto world=scene.world();
			auto& t=scene.topology();
			for (size_t i=0;i<world.size();++i)
				for (auto& part:*t.rows[i].parts) {
					auto tr=world[i]*part.placement;
					for (auto p:scv::triangulate(t.library[part.geometry],.003)) points.push_back(tr(p));
				}
			if (!points.empty()) {
				auto lo=points.front(),hi=lo;
				for (auto p:points) {
					lo.x=std::min(lo.x,p.x); hi.x=std::max(hi.x,p.x);
					lo.y=std::min(lo.y,p.y); hi.y=std::max(hi.y,p.y);
				}
				scale=std::min(30.,30./std::max(.01,hi.y-lo.y));
				offsetX=2-lo.x*scale;
				offsetY=16+(hi.y+lo.y)*scale*.5;
			}
		} catch (const std::exception&) {points.clear();}
	}
};

struct FontSample : widget::TransparentWidget, FontSampleData {
	void draw(const DrawArgs& args) override {
		auto vg=args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg,0,0,182,box.size.y);
		drawText(vg,{0,9},title,12,NVG_ALIGN_LEFT,rgb(0xeeeeee));
		drawText(vg,{0,24},origin,10,NVG_ALIGN_LEFT,rgb(0xa6a6aa));
		nvgRestore(vg);
		nvgSave(vg);
		nvgTranslate(vg,188,0);
		nvgIntersectScissor(vg,0,0,box.size.x-188,box.size.y);
		nvgBeginPath(vg);
		for (size_t i=0;i+2<points.size();i+=3) {
			nvgMoveTo(vg,offsetX+points[i].x*scale,offsetY-points[i].y*scale);
			for (int j=1;j<=2;++j) nvgLineTo(vg,offsetX+points[i+j].x*scale,offsetY-points[i+j].y*scale);
			nvgClosePath(vg);
		}
		nvgFillColor(vg,rgb(0xeeeeee));
		nvgShapeAntiAlias(vg,0);
		nvgFill(vg);
		nvgRestore(vg);
	}
};

struct FavoriteHeart : Choice {
	std::function<bool()> favorite;
	FavoriteHeart() {
		menuIndicator=false;
		label=[]{return std::string();};
	}
	void draw(const DrawArgs& args) override {
		Choice::draw(args);
		auto vg=args.vg;
		bool saved=favorite();
		nvgBeginPath(vg);
		nvgMoveTo(vg,18,30);
		nvgBezierTo(vg,15,27,6,21,6,15);
		nvgBezierTo(vg,6,8,14,6,18,12);
		nvgBezierTo(vg,22,6,30,8,30,15);
		nvgBezierTo(vg,30,21,21,27,18,30);
		nvgClosePath(vg);
		if (saved) {
			nvgFillColor(vg,brandRed(true));
			nvgFill(vg);
		}
		nvgStrokeWidth(vg,1.6f);
		nvgStrokeColor(vg,saved ? brandRed(true) : rgb(0xcacacc));
		nvgStroke(vg);
	}
};

struct FontBrowser : TextOverlay {
	std::shared_ptr<TextCatalog> catalog=acquireTextCatalog();
	std::vector<TextFace> rows;
	std::vector<FontSample*> samples;
	std::vector<FavoriteHeart*> hearts;
	std::vector<Choice*> entries;
	Choice *filterButton=nullptr,*fileButton=nullptr,*resetButton=nullptr;
	Choice *refreshButton=nullptr,*backButton=nullptr,*nextButton=nullptr;
	int first=0,filter=0,total=0,capacity=0;
	int64_t moduleId;
	float wheel=0;
	void moveRows(int delta) {
		int next=std::clamp(first+delta,0,std::max(0,total-capacity));
		if (first==next) return;
		// Move cached glyphs only. Moving the widgets changes which background
		// paints over a preview when the list scrolls in the opposite direction.
		int distance=next-first;
		if (std::abs(distance)<capacity) {
			for (int k=0;k<capacity-std::abs(distance);++k) {
				int i=distance>0?k:capacity-1-k;
				std::swap(static_cast<FontSampleData&>(*samples[i]),
					static_cast<FontSampleData&>(*samples[i+distance]));
			}
		}
		first=bar->first=next;
		version=0;
	}
	void arrange(float w,float h) override {
		field->box.size.x=w-275;
		filterButton->box.pos.x=w-258;
		fileButton->box.pos.x=resetButton->box.pos.x=w-142;
		demo->box.size.x=w-159;
		refreshButton->box.pos={105,h-36};
		backButton->box.pos={w-254,h-36};
		nextButton->box.pos={w-136,h-36};
		bar->box={{w-26,77},{14,h-125}};
		int n=std::max(1,int((h-121)/42));
		if (n!=capacity) {
			capacity=n;
			version=0;
			while (int(rows.size())<capacity) addRow();
		}
		float pitch=(h-121)/capacity;
		for (int i=0;i<capacity;++i) {
			float y=77+i*pitch;
			hearts[i]->box.pos.y=y+(pitch-42)*.5f;
			entries[i]->box={{52,y},{w-84,pitch-4}};
			samples[i]->box={{60,y+(pitch-36)*.5f},{w-97,32}};
		}
	}
	ui::TextField* demo=new ui::TextField;
	std::string query,sample,initialSample;
	uint64_t version=0;
	inline static constexpr const char* filters[]={"All","Favorites","Variable","Project","Local","System","Bundled"};
	explicit FontBrowser(VectorText* m):TextOverlay(374),moduleId(m->id) {
		bar->jump=[this](int target){moveRows(target-first);};
		card->scroll=[this](const HoverScrollEvent& e) {
			if (e.pos.y<77 || e.pos.y>=77+bar->box.size.y || !e.scrollDelta.y) return false;
			if (wheel*e.scrollDelta.y<0) wheel=0;
			wheel+=e.scrollDelta.y;
			const int steps=int(wheel/42.f);
			wheel-=steps*42.f;
			if (steps) moveRows(-steps);
			return true;
		};
		initialSample=m->doc.text.substr(0,m->doc.text.find_first_of("\r\n"));
		if (initialSample.empty()) initialSample="Signal Cult";
		demo->box={{12,44},{401,25}};
		demo->placeholder="Preview text";
		demo->setText(initialSample);
		demo->selectAll();
		field->nextField=demo;
		demo->prevField=field;
		card->addChild(demo);
		resetButton=textButton(card,{{418,44},{130,25}},[]{return "Use patch text";},[this]{
			demo->setText(initialSample);
			APP->event->setSelectedWidget(demo);
			demo->selectAll();
		});
		field->box={{12,12},{285,25}};
		field->placeholder="Search family or style";
		filterButton=textButton(card,{{302,12},{111,25}},[this]{return filters[filter];},[this]{filter=(filter+1)%7;first=0;wheel=0;version=0;});
		fileButton=textButton(card,{{418,12},{130,25}},[]{return "Add font file";},[this]{
			auto path=textFile(true);
			if (path.empty()) return;
			auto& c=*catalog;
			if (std::find(c.files.begin(),c.files.end(),path)==c.files.end()) c.files.push_back(path);
			c.save();
			c.refresh=true;
			filter=4;
			first=0;wheel=0;
			field->setText("");
			version=0;
		});
		refreshButton=textButton(card,{{105,338},{195,24}},[this]{
			return catalog->job.valid()?std::string("Scanning..."):string::f("%d faces / Refresh",total);
		},[this]{catalog->refresh=true;});
		backButton=textButton(card,{{306,338},{112,24}},[]{return "Previous";},[this]{moveRows(-capacity);});
		nextButton=textButton(card,{{424,338},{124,24}},[this]{return string::f("Next  %d-%d",total?first+1:0,std::min(first+capacity,total));},
			[this]{moveRows(capacity);});
	}
	void addRow() {
		int i=int(rows.size());
		rows.emplace_back();
		float y=77+i*42;
		auto heart=new FavoriteHeart;
		hearts.push_back(heart);
		heart->box={{12,y},{36,38}};
		heart->favorite=[this,i]{return catalog->favorites.count(rows[i].id)>0;};
		card->addChild(heart);
		heart->open=[this,i]{
			auto& c=*catalog;
			auto key=rows[i].id;
			if (key.empty()) return;
			if (!c.favorites.erase(key)) c.favorites.insert(key);
			c.save();
			version=0;
		};
		auto entry=textButton(card,{{52,y},{496,38}},[]{return std::string();},[this,i,id=moduleId]{
			auto& face=rows[i];
			if (face.id.empty()) return;
			if (auto t=sc::findModule<VectorText>(id)) {
				auto d=t->doc;
				d.font=face.id;
				d.name=face.name;
				if (t->doc.font!=d.font) {
					d.tags={};
					int n=0;
					for (std::string preferred:{"wght","wdth","slnt"})
						for (auto& a:face.axes) if (a.tag==preferred && n<3) d.tags[n++]=a.tag;
					for (auto& a:face.axes)
						if (n<3 && std::find(d.tags.begin(),d.tags.end(),a.tag)==d.tags.end()) d.tags[n++]=a.tag;
					t->edit(d);
				}
			}
			requestDelete();
		});
		entries.push_back(entry);
		samples.push_back(new FontSample);
		samples[i]->box={{60,y+3},{483,32}};
		card->addChild(samples[i]);
	}
	void step() override {
		TextOverlay::step();
		auto& c=*catalog;
		c.poll();
		if (query!=field->text) {query=field->text;first=0;wheel=0;version=0;}
		if (sample!=demo->text) {
			sample=demo->text;
			if (version==c.version)
				for (int i=0;i<capacity;++i)
					if (!rows[i].id.empty()) samples[i]->update(rows[i],sample);
		}
		if (version==c.version) return;
		version=c.version;
		std::vector<TextFace> hits;
		for (auto& face:c.faces) {
			if (filter==1 && !c.favorites.count(face.id)) continue;
			if (filter==2 && face.axes.empty()) continue;
			if (filter>=3 && face.origin!=filters[filter]) continue;
			if (string::lowercase(face.name).find(string::lowercase(query))!=std::string::npos) hits.push_back(face);
		}
		total=int(hits.size());
		first=std::min(first,std::max(0,total-capacity));
		bar->count=total;
		bar->capacity=capacity;
		bar->first=first;
		for (int i=0;i<int(rows.size());++i) {
			int k=first+i;
			bool show=i<capacity && k<total;
			hearts[i]->setVisible(show);
			entries[i]->setVisible(show);
			samples[i]->setVisible(show);
			if (!show) {rows[i]={};continue;}
			rows[i]=hits[k];
			auto& f=rows[i];
			samples[i]->update(f,sample);
		}
	}
};

struct TextInput : ui::TextField {
	VectorText* source=nullptr;
	void step() override {
		if (source && APP->event->getSelectedWidget()!=this && text!=source->doc.text) setText(source->doc.text);
		ui::TextField::step();
	}
	void onDeselect(const DeselectEvent& e) override {
		if (source && text!=source->doc.text && text.size()<=16384) {
			auto d=source->doc;
			d.text=text;
			source->edit(d);
		}
		ui::TextField::onDeselect(e);
	}
};

struct VectorTextState : VectorState {
	std::string cachedText;
	static constexpr int outputCount = 1;
	std::shared_ptr<TextCatalog> catalog=acquireTextCatalog();
	typography::Layout layout;
	Frame evaluateVector(const RenderContext& context,int,const scv::Scene*) override {
		auto& m=*static_cast<VectorText*>(module);
		auto& c=*catalog;
		c.poll(context.offline && !m.doc.font.empty());
		if (c.faces.empty()) return {{},"Missing bundled font"};
		auto f=c.find(m.doc.font);
		if (!f) f=&c.faces.front();
		// Check optional left-docked TextCue expander.
		TextDoc activeDoc = m.doc;
		uint64_t cueKey = 0;
		int cueIdx = -2;
		auto* exp = m.leftExpander.module;
		if (exp && exp->model && exp->model->plugin == pluginInstance &&
		    exp->model->slug == "TextCue" && !exp->isBypassed()) {
			auto* cue = static_cast<TextCue*>(exp);
			const auto resolved = cue->resolveForRender(context.time);
			if (resolved.active) {
				activeDoc.text = resolved.text;
				cueKey = resolved.rev;
				cueIdx = resolved.index;
			}
		}
		std::vector<double> values{double(c.version), double(cueKey), double(cueIdx)};
		for (int i=0;i<8;++i) values.push_back(m.value(i));
		if (cachedText == activeDoc.text && cache[0].matches(m.revision,values)) return cache[0].frame;
		cachedText = activeDoc.text;
		typography::Settings s{values[3]*.01,values[4],values[5],values[6]*.01,values[7]*.01};
		for (int i=0;i<3;++i) s.axes[i]=float(values[i+8]*.01);
		return cache[0].store(m.revision,std::move(values),result(layout.make(*f,activeDoc,s)));
	}
};

struct TextCueLinkOverlay : widget::TransparentWidget {
	bool linked = false;
	float flash = 0.f;
	void draw(const DrawArgs& args) override {
		if (!linked && flash <= 0.01f) return;
		auto* vg = args.vg;
		const auto font = APP->window->uiFont;
		nvgSave(vg);

		// Subtle dim tint + accent outline around static text field
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 12.f, 46.f, 258.f, 49.f, 3.f);
		nvgFillColor(vg, nvgRGBA(16, 16, 20, 92));
		nvgFill(vg);
		nvgStrokeColor(vg, nvgRGBA(229, 51, 75, int(115 + flash * 140)));
		nvgStrokeWidth(vg, 1.f + flash * .8f);
		nvgStroke(vg);

		// "<- CUE" pill in top-right corner of the text input field
		const float px = 223.f, py = 49.5f, pw = 43.f, ph = 13.5f;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, px, py, pw, ph, 2.5f);
		const int g = int(51 + flash * 170);
		const int b = int(75 + flash * 150);
		nvgFillColor(vg, nvgRGB(std::min(255, int(229 + flash * 26)), std::min(255, g), std::min(255, b)));
		nvgFill(vg);
		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.5f);
			nvgFillColor(vg, flash > 0.5f ? nvgRGB(24, 24, 26) : nvgRGB(252, 252, 252));
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgText(vg, px + pw * .5f, py + ph * .5f, "< CUE", nullptr);
		}

		// Left-edge seam bridge LED (aligns with TextCue's right-edge LED at y=70.5)
		const float sy = 70.5f;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, sy - 11.f, 7.f, 22.f, 2.5f);
		nvgFillColor(vg, nvgRGBA(229, 51, 75, int(48 + flash * 130)));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 1.f, sy - 8.f, 3.5f, 16.f, 1.5f);
		nvgFillColor(vg, nvgRGB(std::min(255, int(229 + flash * 26)), std::min(255, int(51 + flash * 195)), std::min(255, int(75 + flash * 170))));
		nvgFill(vg);

		nvgRestore(vg);
	}
};

struct VectorTextPanel : EvaluationPanel<VectorPanel, VectorTextState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorTextState>;
	inline static constexpr const char* groups[]={"Character","Word","Line","Block"};
	inline static constexpr const char* horizontal[]={"Left","Center","Right"};
	inline static constexpr const char* vertical[]={"Top","Middle","Bottom"};
	TextCueLinkOverlay* cueOverlay = nullptr;
	explicit VectorTextPanel(VectorText* m): Adapter(m,"Text",24) {
		auto* input=new TextInput;
		input->multiline=true;
		input->box={{12,46},{258,49}};
		input->source=m;
		input->setText(m?m->doc.text:"SIGNAL CULT");
		addChild(input);
		cueOverlay = new TextCueLinkOverlay;
		cueOverlay->box = {{0.f, 0.f}, {box.size.x, 100.f}};
		addChild(cueOverlay);
		textButton(this,{{276,46},{72,49}},[]{return "Edit...";},[m]{if(m) APP->scene->addChild(new TextEditor(m));})->symbol("edit",true);
		textButton(this,{{12,100},{336,24}},[this,m]{
			if (!m) return std::string("Oxanium SemiBold");
			auto& c=*renderer.catalog;
			auto f=c.find(m->doc.font);
			if (!f) return (c.job.valid()?"Loading  ":"Missing  ")+m->doc.name+" / Oxanium";
			return f->name+"  /  "+f->origin+(renderer.layout.missingGlyphs?"  /  Missing glyph":"");
		},[m]{if(m) APP->scene->addChild(new FontBrowser(m));},true);
		auto menu=[&](math::Rect rect,int TextDoc::*key,const char* const* names,int n){
			textButton(this,rect,[=]{return names[m?m->doc.*key:0];},[=]{
				if (!m) return;
				auto popup=createMenu();
				for (int k=0;k<n;++k)
					popup->addChild(createMenuItem(names[k],CHECKMARK(m->doc.*key==k),[=,id=m->id]{
						if (auto t=sc::findModule<VectorText>(id)) {
							auto d=t->doc;
							d.*key=k;
							t->edit(d);
						}
					}));
			},true);
		};
		menu({{12,129},{165,22}},&TextDoc::horizontal,horizontal,3);
		menu({{183,129},{165,22}},&TextDoc::vertical,vertical,3);
		const char* names[]={"SIZE","TRACKING","LEADING","REVEAL","OFFSET"};
		for (int col=0;col<2;++col)
			addChild(new Section({{12.f+171*col,156},{165,126}},Section::Controls,4));
		for (int i=0;i<8;++i) {
			float x=i<4?31:202,y=171.75f+31.5f*(i%4);
			addInput(createInputCentered<CvPort>({x,y},m,i));
			auto knobs=sc::ui::addCvKnobPair(*this,{x+125.f,y},m,i,8+i,
				[m,i]{return m?m->visual(i):sc::ui::CvKnobVisualState{};},accent);
			registerCvRow(getInput(i), x+125.f, knobs);
			if (i<5) {
				addChild(new Caption({x+18,y-5},names[i],NVG_ALIGN_LEFT));
				auto label=new sc::ui::Caption({x+18,y},{86,13},"");
				label->align=NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE;
				addChild(label);
				readouts.push_back([m,label,i]{
					if (m) label->text=string::f(i==1||i==2?"%.2f em":"%.1f%%",m->value(i));
				});
			} else {
				int j=i-5;
				textButton(this,{{x+18,y-11},{90,22}},[this,m,j]{
					auto f=m?renderer.catalog->find(m->doc.font):nullptr;
					if (f) for (auto& a:f->axes) if (a.tag==m->doc.tags[j])
						return a.tag+string::f(" %.3g",a.low+(a.high-a.low)*m->value(j+5)*.01);
					return string::f("Axis %c -",'A'+j);
				},[this,m,j]{
					auto f=m?renderer.catalog->find(m->doc.font):nullptr;
					if (!f || f->axes.empty()) return;
					auto popup=createMenu();
					auto add=[&](std::string tag){
						popup->addChild(createMenuItem(tag.empty()?"Off":tag,CHECKMARK(m->doc.tags[j]==tag),[id=m->id,j,tag]{
							if (auto t=sc::findModule<VectorText>(id)) {
								auto d=t->doc;
								for (auto& other:d.tags) if (other==tag) other.clear();
								d.tags[j]=tag;
								t->edit(d);
							}
						}));
					};
					add("");
					for (auto& a:f->axes) add(a.tag);
				},true);
				readouts.push_back([this,m,j,knobs]{
					auto f=m?renderer.catalog->find(m->doc.font):nullptr;
					bool active=f && std::any_of(f->axes.begin(),f->axes.end(),[m,j](auto& a){return a.tag==m->doc.tags[j];});
					knobs.ring->setVisible(active);
					knobs.center->setVisible(active);
				});
			}
		}
		addChild(new Caption({14,296},"GROUP BY",NVG_ALIGN_LEFT));
		addChild(new Caption({161,296},"REVEAL MODE",NVG_ALIGN_LEFT));
		menu({{12,306},{142,26}},&TextDoc::group,groups,4);
		textButton(this,{{159,306},{143,26}},[m]{return m && m->doc.reflow?"Reflow":"Keep layout";},[m]{
			if(m) {auto d=m->doc;d.reflow=!d.reflow;m->edit(d);}
		});
		ports(-1);
	}
	void step() override {
		if (module) {
			renderer.catalog->poll();
			if (cueOverlay) {
				auto* exp = module->leftExpander.module;
				const bool hasCue = !module->isBypassed() && exp && exp->model && exp->model->plugin == pluginInstance &&
					exp->model->slug == "TextCue" && !exp->isBypassed();
				cueOverlay->linked = hasCue;
				cueOverlay->flash = hasCue ? static_cast<TextCue*>(exp)->trigFlash.load(std::memory_order_relaxed) : 0.f;
			}
		}
		VectorPanel::step();
	}
};
}
