# Score research and rights notes

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [P3 lab](P3.md)

This is an engineering record of an initial public search. It does not establish freedom to operate or the patentability of a new feature.

## Origins and implementation boundary

[Janusz Podrazik describes the creation of Opusmodus](https://opusmodus.com/about.html). That account does not establish that the product or its notation is public domain. The underlying idea of composing with a visual Lisp-based environment has an independent research history. [IRCAM describes OpenMusic](https://forum.ircam.fr/projects/detail/openmusic/) and [Peeters and Assayag's ISMIR 2002 tutorial](https://ismir2002.ircam.fr/tutorials/assayag.pdf) discusses representations and OpenMusic. The tutorial is dated evidence for those specific ideas. It cannot establish the history of every proposed Score operation.

P3 implements its own C++ event recorder, deterministic node evaluator and local exchange of previous-sample notes and CV. It uses Rack and the Signal Cult kit. No Opusmodus or OpenMusic source, libraries, illustrations or manual passages entered the module. No executable OMN parser, Lisp evaluator, accompaniment database or algorithm for searching stored accompaniment patterns is included. The source of the reference chord is the project's own D–F–A fixture.

## Patent search scope

An initial indexed web search of Google Patents for Opusmodus and Janusz Podrazik found no direct match. Names can change and patent claims often omit product names. A functional search for real-time accompaniment returned patents and applications including the following.

- [US9798805B2, claim 1](https://patents.google.com/patent/US9798805B2/en#claims) includes an analyzer, generation of a query using musical characteristics and additional preferences or rules, retrieval of a pattern from a music database and its use for live accompaniment. P3 transforms current input and replays a single explicitly retained gesture. It does not generate that query or retrieve accompaniment from such a database. This comparison covers one claim only.
- [EP3048607A2](https://patents.google.com/patent/EP3048607A2/en) is a published application about transcription and accompaniment. A publication number alone says nothing conclusive about enforceability. P3 receives pitch and gate voltages directly. It does not transcribe an audio recording.

Before public distribution, identify the countries of use and distribution, search by function and classification, then check relevant families, current independent claims, amendments, grants, expiry and national status in official registers. Include real-time event routing, coupled audiovisual control and gesture capture in the search. Record an element-by-element comparison against the release revision. A patent professional can assess residual risk. [DPMA research guidance](https://www.dpma.de/recherchieren/schutzrechte-recherchieren/patente-recherchieren) provides starting points.

## Later milestones

For P4, separate syntax compatibility from copied implementation or expressive manual material. The [CJEU judgment in SAS Institute v World Programming, C-406/10](https://eur-lex.europa.eu/legal-content/DE/TXT/?uri=CELEX%3A62010CJ0406) deals with software copyright, including functionality, language and file formats. It does not clear patents, trademark use, contract obligations or copying of protected expression. Use independent examples and lawfully obtained test data. Review applicable licenses and name use before making compatibility claims.

If a new technical mechanism may merit protection, assess it before public disclosure. [EPO guidance on computer programs](https://www.epo.org/en/legal/guidelines-epc/2026/g_ii_3_6.html) discusses further technical effect. [DPMA protection requirements](https://www.dpma.de/schuetzen/patente/patentschutz/schutzvoraussetzungen) explain novelty and inventive step. The general idea of visually connecting musical operations already has documented antecedents. Focus an invention review on a specific technical mechanism and measurable effect.
