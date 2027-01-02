# Changelog

## [0.8.0](https://github.com/boreale-labs/boreale-kit/compare/v0.7.0...v0.8.0) (2027-01-02)


### ⚠ BREAKING CHANGES

* **app:** paths::data_dir() is config/boreale/<app>, set_data_id() is replaced by set_data_dir(), and pack_keep::own_paths() takes no argument.

### 🚀 Features

* **about:** Help and about in short screens ([#188](https://github.com/boreale-labs/boreale-kit/issues/188)) ([7d0c58e](https://github.com/boreale-labs/boreale-kit/commit/7d0c58e7c7a3e9b9f9ec797217325b072d3f5038))
* **activity:** take the start-up screens and the sidebar logic from the apps ([#121](https://github.com/boreale-labs/boreale-kit/issues/121)) ([0fc5b39](https://github.com/boreale-labs/boreale-kit/commit/0fc5b39e6433ec6ebaae85bd3a8f7da8065ef0f7))
* **agent:** carry the Switch 2 agent plugin in the kit ([#230](https://github.com/boreale-labs/boreale-kit/issues/230)) ([aedef65](https://github.com/boreale-labs/boreale-kit/commit/aedef65b594690414acdb427a0a857bf3aaf6d86))
* **agent:** compare the agent by version and keep the previous one ([#127](https://github.com/boreale-labs/boreale-kit/issues/127)) ([af82179](https://github.com/boreale-labs/boreale-kit/commit/af821793a5d5708ac36c0af22255abfff514ee21))
* **agent:** start the Switch 2 plugin with kaiHEN by default ([#243](https://github.com/boreale-labs/boreale-kit/issues/243)) ([0f86384](https://github.com/boreale-labs/boreale-kit/commit/0f863848f008c5ef58856720702dd5da38a7bfe9))
* **appearance:** offer the Switch's own look, and keep Boréale as Aurore's default ([#152](https://github.com/boreale-labs/boreale-kit/issues/152)) ([e82f3d5](https://github.com/boreale-labs/boreale-kit/commit/e82f3d53944fdc87be78e7ebf227f0b7b3d0a36e))
* **app:** move each app under switch/boreale and config/boreale ([#250](https://github.com/boreale-labs/boreale-kit/issues/250)) ([183369d](https://github.com/boreale-labs/boreale-kit/commit/183369dfc4191a74bbca1063f40a95beee1da144))
* **apps:** add the screen of the apps and companions that work with the app ([#238](https://github.com/boreale-labs/boreale-kit/issues/238)) ([38ede50](https://github.com/boreale-labs/boreale-kit/commit/38ede50b3eeb139e3b47bc3432a34fe13afe22bd))
* **app:** share the linked apps line, the start order and the simulator helpers ([#251](https://github.com/boreale-labs/boreale-kit/issues/251)) ([c35471b](https://github.com/boreale-labs/boreale-kit/commit/c35471b977be123b44aef6591d26b2010d75a418))
* **backup:** compress each JSON entry of an app's backup on its own ([#232](https://github.com/boreale-labs/boreale-kit/issues/232)) ([65e965c](https://github.com/boreale-labs/boreale-kit/commit/65e965c15861a87e595f5b0cc056ac9b42d7812d))
* **backup:** finish a sending with the console's agent when the app is closed ([#231](https://github.com/boreale-labs/boreale-kit/issues/231)) ([46ed4e3](https://github.com/boreale-labs/boreale-kit/commit/46ed4e3cbd80d03437c5be0e4405f57e35c13008))
* **backup:** keep an app's encrypted backups on a Lantern server ([#149](https://github.com/boreale-labs/boreale-kit/issues/149)) ([41344ce](https://github.com/boreale-labs/boreale-kit/commit/41344cedf007e56cec4739e2dccf35c358c2c3f7))
* **backup:** restore part of a backup without downloading the rest ([#241](https://github.com/boreale-labs/boreale-kit/issues/241)) ([3ada24d](https://github.com/boreale-labs/boreale-kit/commit/3ada24d03caf105db13208fb593b4041ba43a8cf))
* **backups:** choose what a backup holds, and say it to a server that asks ([#235](https://github.com/boreale-labs/boreale-kit/issues/235)) ([c227902](https://github.com/boreale-labs/boreale-kit/commit/c227902f765cdd709d505355395b479155ecbf66))
* **backup:** show how far a backup is and what it holds ([#224](https://github.com/boreale-labs/boreale-kit/issues/224)) ([03a1375](https://github.com/boreale-labs/boreale-kit/commit/03a1375927c243be9b1ba1b41ba438484a03226e))
* **changelog:** sort a changelog by subject and make it pleasant to read ([#190](https://github.com/boreale-labs/boreale-kit/issues/190)) ([605a50a](https://github.com/boreale-labs/boreale-kit/commit/605a50a0e31b21fe3ee98b3acf56104482bc62c9))
* **component:** add the Components screens ([#129](https://github.com/boreale-labs/boreale-kit/issues/129)) ([47a2462](https://github.com/boreale-labs/boreale-kit/commit/47a24629f5d92a1c7000ffb34fe69edcfa415e5d))
* **component:** offer only an agent this app can use, and say when the app comes first ([#134](https://github.com/boreale-labs/boreale-kit/issues/134)) ([b4d85be](https://github.com/boreale-labs/boreale-kit/commit/b4d85bed1809a6bf800978c9fa2f34fb0ab2a994))
* **components:** number a module on its own and tell equal versions apart ([#221](https://github.com/boreale-labs/boreale-kit/issues/221)) ([accc9b5](https://github.com/boreale-labs/boreale-kit/commit/accc9b5f9b364f664b03d6cd650eec507344e955))
* **core:** block HOME and hold the exit during critical writes ([#117](https://github.com/boreale-labs/boreale-kit/issues/117)) ([e2239fe](https://github.com/boreale-labs/boreale-kit/commit/e2239fe26d7ed0dd59afead8eb983977ac47b056))
* **core:** detect the system platform (Atmosphère, kaiHEN) and the Switch 2 ([#108](https://github.com/boreale-labs/boreale-kit/issues/108)) ([48a9b6c](https://github.com/boreale-labs/boreale-kit/commit/48a9b6c0c27cb61bf3a0134f933f3c5a9a888a36))
* **core:** open sealed boxes in C and describe the backup outbox ([#222](https://github.com/boreale-labs/boreale-kit/issues/222)) ([b75c03e](https://github.com/boreale-labs/boreale-kit/commit/b75c03e986596800e75931aae10b1df9b1cdb766))
* **core:** platform capabilities, title id families and a startup report ([#118](https://github.com/boreale-labs/boreale-kit/issues/118)) ([4dc47e2](https://github.com/boreale-labs/boreale-kit/commit/4dc47e27a07f6637476b224abc6e373d6a8a977e))
* **diagnostics:** report a restart needed after an Atmosphère update ([#113](https://github.com/boreale-labs/boreale-kit/issues/113)) ([801222a](https://github.com/boreale-labs/boreale-kit/commit/801222ad973d54b17d769acdf3efd30de72b4184))
* **error:** hints for microSD and sigpatches errors ([#111](https://github.com/boreale-labs/boreale-kit/issues/111)) ([dc9642a](https://github.com/boreale-labs/boreale-kit/commit/dc9642aea3c4c980f46f4767f6e5e36f1af4c4fe))
* **export:** share the export of a list between the apps ([#139](https://github.com/boreale-labs/boreale-kit/issues/139)) ([dacd6d8](https://github.com/boreale-labs/boreale-kit/commit/dacd6d83e6bf563598f35a96287c305c4efb25b1))
* **festive:** wear the feasts in the landscape of Horizon ([#189](https://github.com/boreale-labs/boreale-kit/issues/189)) ([1d20d91](https://github.com/boreale-labs/boreale-kit/commit/1d20d9101e389bc6e9afdb1189450c76627bc2a0))
* **games:** share the console's games and their icons between the apps ([#136](https://github.com/boreale-labs/boreale-kit/issues/136)) ([3dcd21b](https://github.com/boreale-labs/boreale-kit/commit/3dcd21b19b547f762f83b67585c520703b57cbe3))
* **github:** share the sign-in and the developer mode between the apps ([#186](https://github.com/boreale-labs/boreale-kit/issues/186)) ([e23c0db](https://github.com/boreale-labs/boreale-kit/commit/e23c0dbb3618c6ee8ab075e3340225c3877a6678))
* **haptics:** add optional controller vibration for confirmations, done and errors ([#114](https://github.com/boreale-labs/boreale-kit/issues/114)) ([975b5af](https://github.com/boreale-labs/boreale-kit/commit/975b5af80cc6f8643a9d388751babfad54ecb489))
* **help:** a mark on a setting's row and its help in a popup ([#172](https://github.com/boreale-labs/boreale-kit/issues/172)) ([b3cf7f5](https://github.com/boreale-labs/boreale-kit/commit/b3cf7f517d822e61c41c36122ecda36d0ae3fb31))
* **home:** add the shared screens of the Horizon look ([#168](https://github.com/boreale-labs/boreale-kit/issues/168)) ([e126bf7](https://github.com/boreale-labs/boreale-kit/commit/e126bf741ce23c5155a149c2b537ab353d0e99ea))
* **home:** draw the Mosaic main screen on a landscape ([#164](https://github.com/boreale-labs/boreale-kit/issues/164)) ([ccbcaf9](https://github.com/boreale-labs/boreale-kit/commit/ccbcaf91802039606293b9ca28ad31cb101139c6))
* **home:** show the main screen in large tiles under the Mosaic appearance ([#154](https://github.com/boreale-labs/boreale-kit/issues/154)) ([f4bc03a](https://github.com/boreale-labs/boreale-kit/commit/f4bc03a5ff9a8a24d32050ab4529aabae9c6b260))
* **horizon:** share what goes over the landscape, and a picture's night ([#173](https://github.com/boreale-labs/boreale-kit/issues/173)) ([77fe7b8](https://github.com/boreale-labs/boreale-kit/commit/77fe7b8f4aae27ab102435e9011d747ea55b68f8))
* **horizon:** the landscape on every screen, the house in winter and asleep ([#170](https://github.com/boreale-labs/boreale-kit/issues/170)) ([11b8c3e](https://github.com/boreale-labs/boreale-kit/commit/11b8c3e9a7408d6cba910a2086bed22a1b04814d))
* **http:** tell the bytes of an in-memory answer as they come in ([#226](https://github.com/boreale-labs/boreale-kit/issues/226)) ([073587d](https://github.com/boreale-labs/boreale-kit/commit/073587de680871a675c95ea56d4452990714ce02))
* **keep-awake:** keep the console awake during long jobs ([#112](https://github.com/boreale-labs/boreale-kit/issues/112)) ([cc176db](https://github.com/boreale-labs/boreale-kit/commit/cc176db4a216d211f9e3d29fefd9420c3b72bd32))
* **keys:** one key for one action in every app ([#208](https://github.com/boreale-labs/boreale-kit/issues/208)) ([0bc6a55](https://github.com/boreale-labs/boreale-kit/commit/0bc6a550410b6ffdf7ad2c06ccb2507cfdcb6c5b))
* **lantern:** add the other server that one of yours names ([#200](https://github.com/boreale-labs/boreale-kit/issues/200)) ([73aee04](https://github.com/boreale-labs/boreale-kit/commit/73aee04e14abde539faf336f987f1011f2403910))
* **lantern:** lead from a targeted message to what is shared ([#163](https://github.com/boreale-labs/boreale-kit/issues/163)) ([97aa5ee](https://github.com/boreale-labs/boreale-kit/commit/97aa5ee00145aa9ba59d1ec9a7b928d1cab3c3e2))
* **lantern:** lead to the agreement from messages, backups and account ([#219](https://github.com/boreale-labs/boreale-kit/issues/219)) ([f2e5c26](https://github.com/boreale-labs/boreale-kit/commit/f2e5c261396fd9eb1a9f075554e74e76b0539f41))
* **lantern:** let the user order their servers and keep one apart ([#195](https://github.com/boreale-labs/boreale-kit/issues/195)) ([93a4510](https://github.com/boreale-labs/boreale-kit/commit/93a4510643e01bf85883a4440582e0619fad3920))
* **lantern:** one screen for the servers, the same in every app ([#215](https://github.com/boreale-labs/boreale-kit/issues/215)) ([41cde17](https://github.com/boreale-labs/boreale-kit/commit/41cde17985c4a1443a4f24c8e48af1f7e057ebab))
* **lantern:** say when a server is in maintenance ([#197](https://github.com/boreale-labs/boreale-kit/issues/197)) ([d2184f4](https://github.com/boreale-labs/boreale-kit/commit/d2184f4dea80b19a16f37d9ea6ab394560bc20cc))
* **lantern:** share finding a server and the backup of the day ([#160](https://github.com/boreale-labs/boreale-kit/issues/160)) ([84382a0](https://github.com/boreale-labs/boreale-kit/commit/84382a05c9c5bd9e53365e173070c24cd6ce74f4))
* **lantern:** share how fast downloads go with their server, if the player agrees ([#194](https://github.com/boreale-labs/boreale-kit/issues/194)) ([8ab230b](https://github.com/boreale-labs/boreale-kit/commit/8ab230b5bbf763a4aaa0285ec85a82e99cf90de5))
* **lantern:** share reading and telling a server's messages ([#162](https://github.com/boreale-labs/boreale-kit/issues/162)) ([2f086b9](https://github.com/boreale-labs/boreale-kit/commit/2f086b920c4b97c0acd2006d6e63aeb4c85f735e))
* **lantern:** share the Lantern servers between the Boréale apps ([#212](https://github.com/boreale-labs/boreale-kit/issues/212)) ([c39579f](https://github.com/boreale-labs/boreale-kit/commit/c39579fe775ae84243ada7808d5c1694ca74678c))
* **lantern:** show what a server requires before pairing, and where a pairing stands ([#213](https://github.com/boreale-labs/boreale-kit/issues/213)) ([c772cb0](https://github.com/boreale-labs/boreale-kit/commit/c772cb0030968f75e91c3bc54af05935ec375576))
* **lantern:** synchronise a server from My account, sign in again only when it serves ([#229](https://github.com/boreale-labs/boreale-kit/issues/229)) ([76ed443](https://github.com/boreale-labs/boreale-kit/commit/76ed4436fd1d1ec3ec29ccb5cd5c4bed154689a5))
* **lantern:** turn a server's services on and off ([#249](https://github.com/boreale-labs/boreale-kit/issues/249)) ([8a8b487](https://github.com/boreale-labs/boreale-kit/commit/8a8b487b70d32e1c117c2f20ee9a9167cfe51e52))
* **lantern:** turn each service off from the console, and take a server with no library ([#253](https://github.com/boreale-labs/boreale-kit/issues/253)) ([7419d9c](https://github.com/boreale-labs/boreale-kit/commit/7419d9c1ebba496c749ddfe8d90ec43be91bd987))
* **lantern:** use a server or a broker without encryption, only when asked ([#244](https://github.com/boreale-labs/boreale-kit/issues/244)) ([e6d8f40](https://github.com/boreale-labs/boreale-kit/commit/e6d8f40d2bd83ee113f804f428f82361f871e6a1))
* **lantern:** wait for one's turn in a server's line ([#199](https://github.com/boreale-labs/boreale-kit/issues/199)) ([ecdc333](https://github.com/boreale-labs/boreale-kit/commit/ecdc33310061f447887f2f8610d1ee0c138eb047))
* **lantern:** withdraw a replaced access, and give Pulka what its sign-in needs ([#157](https://github.com/boreale-labs/boreale-kit/issues/157)) ([83066ba](https://github.com/boreale-labs/boreale-kit/commit/83066ba8303e53ed7a201d5c645b213b40cbbd36))
* **lantern:** withdraw this console's access when a server is disconnected ([#161](https://github.com/boreale-labs/boreale-kit/issues/161)) ([ff42988](https://github.com/boreale-labs/boreale-kit/commit/ff429887d4bb59239cf897c790106dae8e9a97fa))
* **led:** show the work state on the controllers' HOME light ([#115](https://github.com/boreale-labs/boreale-kit/issues/115)) ([5f0316e](https://github.com/boreale-labs/boreale-kit/commit/5f0316eeffb93d4fd9c5c59b901babe376af31b3))
* **library:** tell the console's games from its homebrew, and the choice of which to show ([#206](https://github.com/boreale-labs/boreale-kit/issues/206)) ([16bd985](https://github.com/boreale-labs/boreale-kit/commit/16bd9859af7834fc6379850a331d33318bf07482))
* **link:** seal the broker password of link.conf when every reader can open it ([#237](https://github.com/boreale-labs/boreale-kit/issues/237)) ([c1dddf7](https://github.com/boreale-labs/boreale-kit/commit/c1dddf70f3e199282ee7d4ed1b04510d3f35bd8e))
* **link:** show the broker's settings as a short screen of lines ([#185](https://github.com/boreale-labs/boreale-kit/issues/185)) ([4bd1cb5](https://github.com/boreale-labs/boreale-kit/commit/4bd1cb5648f6b5134abac8cf5e7491d8de2f09c3))
* **log:** write what the journal costs as its last Debug line ([#103](https://github.com/boreale-labs/boreale-kit/issues/103)) ([900c219](https://github.com/boreale-labs/boreale-kit/commit/900c219e83e3c8a6691f684797bdbcc30f65fc68))
* **look:** add the palette Landscape ([#165](https://github.com/boreale-labs/boreale-kit/issues/165)) ([3d41ad1](https://github.com/boreale-labs/boreale-kit/commit/3d41ad1d581b637455c8c28664696d6208daca4d))
* **looks:** list only the palettes that go with the look ([#178](https://github.com/boreale-labs/boreale-kit/issues/178)) ([c96706b](https://github.com/boreale-labs/boreale-kit/commit/c96706b278705007aa89553a878771cc091f7e68))
* **looks:** offer the looks at a first start, each with its palette ([#174](https://github.com/boreale-labs/boreale-kit/issues/174)) ([4cd88ed](https://github.com/boreale-labs/boreale-kit/commit/4cd88ed6c746c62693ee280da7be8193ec35304a))
* **messages:** show a Lantern server's rich messages ([#158](https://github.com/boreale-labs/boreale-kit/issues/158)) ([990459d](https://github.com/boreale-labs/boreale-kit/commit/990459d64825516bad79d6509429becdad735aa0))
* **notices:** list recent messages in the bell, keep what was read in any language ([#144](https://github.com/boreale-labs/boreale-kit/issues/144)) ([5a5c609](https://github.com/boreale-labs/boreale-kit/commit/5a5c60953e3307a6abfb89a237c05c1597dc7a69))
* **notices:** share the notification bell and its list between the apps ([#141](https://github.com/boreale-labs/boreale-kit/issues/141)) ([2736477](https://github.com/boreale-labs/boreale-kit/commit/27364777d1519e120b151475e74b6a2958ab3bd9))
* **pack-keep:** keep the app's modules and settings when a pack is installed ([#203](https://github.com/boreale-labs/boreale-kit/issues/203)) ([d891a21](https://github.com/boreale-labs/boreale-kit/commit/d891a21afbef9e68283352b0bf01ce42aed87fbd))
* **peers:** add the screen two consoles are linked from ([#207](https://github.com/boreale-labs/boreale-kit/issues/207)) ([2f6eb4e](https://github.com/boreale-labs/boreale-kit/commit/2f6eb4e461d66bdc4ef0099503c6b1284b47702a))
* **peers:** add the transport of a link between two consoles ([#204](https://github.com/boreale-labs/boreale-kit/issues/204)) ([341c987](https://github.com/boreale-labs/boreale-kit/commit/341c9877f0e417c5412f5ff6fae4af94c1e71b2f))
* **perf:** let the desktop smokes turn the freeze watch on ([#104](https://github.com/boreale-labs/boreale-kit/issues/104)) ([b5cca82](https://github.com/boreale-labs/boreale-kit/commit/b5cca82c465042dbc938c2351f072cbbf6a11653))
* **perf:** tell counted freezes from loading ones, expose a summary ([#101](https://github.com/boreale-labs/boreale-kit/issues/101)) ([085fa07](https://github.com/boreale-labs/boreale-kit/commit/085fa0735d2774b157a7be160fdead1d7baa18fc))
* **prefs:** add an Appearance preference for the Aurore platform profile ([#119](https://github.com/boreale-labs/boreale-kit/issues/119)) ([af8eef5](https://github.com/boreale-labs/boreale-kit/commit/af8eef5a0b27bf7d25cd21059c7f1afd88460e7c))
* **prefs:** keep the kit's look settings in Aurore's Prefs::extra ([#143](https://github.com/boreale-labs/boreale-kit/issues/143)) ([80296a8](https://github.com/boreale-labs/boreale-kit/commit/80296a899a6d41aa58763dc89c2a0a2f3d70cacc))
* **prefs:** keep the reports' help on Logs and reports ([#182](https://github.com/boreale-labs/boreale-kit/issues/182)) ([41bf572](https://github.com/boreale-labs/boreale-kit/commit/41bf572545ee307599b3c2b6718edc5a2c0bbbb6))
* **prefs:** the shared preferences as a menu of short screens ([#176](https://github.com/boreale-labs/boreale-kit/issues/176)) ([3eb8619](https://github.com/boreale-labs/boreale-kit/commit/3eb8619c54a4cbcb65f60ede9cad18d3cfca7940))
* **relay:** add the linked apps screen, where the parent allows other apps ([#239](https://github.com/boreale-labs/boreale-kit/issues/239)) ([3cb2612](https://github.com/boreale-labs/boreale-kit/commit/3cb2612c5de2adc2bd42c7b3ac95e5244dd43332))
* **relay:** show what each linked app did with the agent ([#242](https://github.com/boreale-labs/boreale-kit/issues/242)) ([3d46195](https://github.com/boreale-labs/boreale-kit/commit/3d4619573063bf99f6fb9ddcfb3b1d14463f9352))
* **rename:** carry an app's files and secrets over to its new name ([#147](https://github.com/boreale-labs/boreale-kit/issues/147)) ([1eb90a6](https://github.com/boreale-labs/boreale-kit/commit/1eb90a6ce38441c5c4aade907049df303037d5ae))
* **server:** read the messages again by themselves, and say when a server takes none ([#150](https://github.com/boreale-labs/boreale-kit/issues/150)) ([695f59f](https://github.com/boreale-labs/boreale-kit/commit/695f59f44f4ec426fc147aa8d0d52ba89b34b267))
* **server:** server card, account and messages screens shared by the apps ([#125](https://github.com/boreale-labs/boreale-kit/issues/125)) ([a56e296](https://github.com/boreale-labs/boreale-kit/commit/a56e296f3c20472323e6b4aae488f0eadf0890ff))
* **servers:** say why an access is suspended and keep the console recognised ([#233](https://github.com/boreale-labs/boreale-kit/issues/233)) ([8b815c3](https://github.com/boreale-labs/boreale-kit/commit/8b815c34dfe519b2e16c64df5a325048cd0a5f34))
* **sharing:** ask once for all a Lantern server wants to know ([#159](https://github.com/boreale-labs/boreale-kit/issues/159)) ([8778790](https://github.com/boreale-labs/boreale-kit/commit/877879002dc71dbebf44daab8cdc015697436e7f))
* **sharing:** say in the bell what was turned off ([#260](https://github.com/boreale-labs/boreale-kit/issues/260)) ([4275b71](https://github.com/boreale-labs/boreale-kit/commit/4275b71a3bcfadbe1fa8883568e28da96fb87817))
* **sign-in:** one sign-in screen for any server, GitHub's first ([#122](https://github.com/boreale-labs/boreale-kit/issues/122)) ([8bb0161](https://github.com/boreale-labs/boreale-kit/commit/8bb01613e12a676e42747e321ff6bf24f52cbc7a))
* **tools:** share the apps' check tools and test headers ([#123](https://github.com/boreale-labs/boreale-kit/issues/123)) ([a119c01](https://github.com/boreale-labs/boreale-kit/commit/a119c01171fc063b4203f23bce0a246d0cf7d4d2))
* **tools:** share the apps' publishing tools ([#245](https://github.com/boreale-labs/boreale-kit/issues/245)) ([547b7de](https://github.com/boreale-labs/boreale-kit/commit/547b7deebf8bb96b6598fafefc00ec7b360aa934))
* **tools:** share the apps' resource checks ([#246](https://github.com/boreale-labs/boreale-kit/issues/246)) ([eb50622](https://github.com/boreale-labs/boreale-kit/commit/eb506229296641a634eb8df1168b41e38951818c))
* **ui:** draw a backdrop behind the console's PIN screen ([#142](https://github.com/boreale-labs/boreale-kit/issues/142)) ([6fb6f52](https://github.com/boreale-labs/boreale-kit/commit/6fb6f52f718da35597582c17722b9c85160319c7))
* **ui:** one ＋ menu for every app, and only the lines they use ([#193](https://github.com/boreale-labs/boreale-kit/issues/193)) ([1ba9115](https://github.com/boreale-labs/boreale-kit/commit/1ba91152d71fa7a217ab1b6280960dee76fca756))
* **ui:** polish the screens the apps share ([#192](https://github.com/boreale-labs/boreale-kit/issues/192)) ([137bc6e](https://github.com/boreale-labs/boreale-kit/commit/137bc6ebe524fb737b70fdcfdc2e7c4cd86ee03a))
* **universe:** list Boréale's sites beside its homebrews ([#223](https://github.com/boreale-labs/boreale-kit/issues/223)) ([b1ef372](https://github.com/boreale-labs/boreale-kit/commit/b1ef372090ccac857be4ffabc17e0a9fed82f30a))
* **update:** check every Boréale app's releases from the kit ([#138](https://github.com/boreale-labs/boreale-kit/issues/138)) ([9d50c34](https://github.com/boreale-labs/boreale-kit/commit/9d50c344995a40221deeae484c31817df140fa25))
* **update:** update the agent, the probe and boot modules like the app ([#128](https://github.com/boreale-labs/boreale-kit/issues/128)) ([48a9f03](https://github.com/boreale-labs/boreale-kit/commit/48a9f0369580796647149a66d8d02a1ade2701e0))
* **web:** share the apps' web simulator page ([#247](https://github.com/boreale-labs/boreale-kit/issues/247)) ([7726223](https://github.com/boreale-labs/boreale-kit/commit/7726223ef9583598384c98f6a3ea66894d0ffd58))


### 🐞 Bug Fixes

* **account:** say what stays shared when signing out alone ([#167](https://github.com/boreale-labs/boreale-kit/issues/167)) ([6397a2e](https://github.com/boreale-labs/boreale-kit/commit/6397a2ed66227664448317ccd05b1d2f1e207214))
* **aurore:** send B to the sidebar after a touch in a tab ([#183](https://github.com/boreale-labs/boreale-kit/issues/183)) ([7510cbc](https://github.com/boreale-labs/boreale-kit/commit/7510cbcac087c27fa2e5c328f80caf812eb6749a))
* **backups:** show the agreement beside the parts and capitalise their names ([#240](https://github.com/boreale-labs/boreale-kit/issues/240)) ([5570ea2](https://github.com/boreale-labs/boreale-kit/commit/5570ea2a273278b121ce52ea59569d7575c8c16d))
* **changelog:** name Pulka's subjects and draw the emoji of a build's title ([#191](https://github.com/boreale-labs/boreale-kit/issues/191)) ([357649c](https://github.com/boreale-labs/boreale-kit/commit/357649cee5dacb5506d0c9cf4eacf46746caf519))
* **component:** place a build of main among the others ([#140](https://github.com/boreale-labs/boreale-kit/issues/140)) ([005e334](https://github.com/boreale-labs/boreale-kit/commit/005e3349a8437d0feeb7c93fb2a3ba9561ead51f))
* **components:** offer each console its own model's components only ([#248](https://github.com/boreale-labs/boreale-kit/issues/248)) ([5ffe83d](https://github.com/boreale-labs/boreale-kit/commit/5ffe83d5fa88427b3f868e47d17c7faf2117815c))
* **core:** read NACP titles tolerantly ([#109](https://github.com/boreale-labs/boreale-kit/issues/109)) ([ea44c76](https://github.com/boreale-labs/boreale-kit/commit/ea44c761acce6467cc6d6d793e15cfce9adec0f3))
* **diagnostics:** keep identifiers out of what leaves the console ([#126](https://github.com/boreale-labs/boreale-kit/issues/126)) ([c4df523](https://github.com/boreale-labs/boreale-kit/commit/c4df52374dc818dc8e2f04751d966b64ab525e03))
* **diagnostics:** no false crash after a restart, no freeze for the report ([#187](https://github.com/boreale-labs/boreale-kit/issues/187)) ([3e8ee35](https://github.com/boreale-labs/boreale-kit/commit/3e8ee35dde6ef581b3c1f4599b4a76dccc31ab8e))
* **files:** tell a read the card stopped from an empty file ([#202](https://github.com/boreale-labs/boreale-kit/issues/202)) ([71c4b49](https://github.com/boreale-labs/boreale-kit/commit/71c4b49f3ec964be48ca73054d85b65538524282))
* **home:** follow a palette with its own picture ([#169](https://github.com/boreale-labs/boreale-kit/issues/169)) ([9d85122](https://github.com/boreale-labs/boreale-kit/commit/9d85122103cab917d80e93ff14b5f428e40e7b23))
* **home:** show a tab count in the menu as the sidebar disc ([#227](https://github.com/boreale-labs/boreale-kit/issues/227)) ([17a0664](https://github.com/boreale-labs/boreale-kit/commit/17a066420e5de79f62dac594e774e90fec943dda))
* **horizon:** its own shore over the Landscape palette ([#171](https://github.com/boreale-labs/boreale-kit/issues/171)) ([49da178](https://github.com/boreale-labs/boreale-kit/commit/49da1781cbde91bb40ee9ccf7c6b8e9798703cf0))
* **http:** refuse a pinned key on the console ([#254](https://github.com/boreale-labs/boreale-kit/issues/254)) ([0fb1828](https://github.com/boreale-labs/boreale-kit/commit/0fb18289259603df6a9b5e1bd928d9ab2c7ad355))
* **i18n:** one tone per language in the kit's texts ([#133](https://github.com/boreale-labs/boreale-kit/issues/133)) ([d33cd15](https://github.com/boreale-labs/boreale-kit/commit/d33cd1540840137c297229e0bb3dfb3f4eff3d2a))
* **i18n:** translate the kit's texts still in English ([#130](https://github.com/boreale-labs/boreale-kit/issues/130)) ([c8d72da](https://github.com/boreale-labs/boreale-kit/commit/c8d72dae7663f269671d4ce3db056bf63417aa11))
* **input:** leave the Y key to Aurore's key map ([#151](https://github.com/boreale-labs/boreale-kit/issues/151)) ([94b4874](https://github.com/boreale-labs/boreale-kit/commit/94b48741f87b060e38f53f5fd35d765355ee58bb))
* **lantern:** draw the icon of choosing who to write to on an older Aurore ([#166](https://github.com/boreale-labs/boreale-kit/issues/166)) ([9b27fbc](https://github.com/boreale-labs/boreale-kit/commit/9b27fbc63b8254ae606d40bb1c4c1a2375960bd4))
* **lantern:** finish the common servers screen ([#218](https://github.com/boreale-labs/boreale-kit/issues/218)) ([4936a29](https://github.com/boreale-labs/boreale-kit/commit/4936a294ce6e1ea69804c3f3cfc3e2bf3c360c8e))
* **lantern:** name an approval page without https, and erasing once stopped ([#156](https://github.com/boreale-labs/boreale-kit/issues/156)) ([37da644](https://github.com/boreale-labs/boreale-kit/commit/37da644a3c2ee32c9d099e7214ed5ac58d92799e))
* **lantern:** offer the backups to a console that must sign in again ([#252](https://github.com/boreale-labs/boreale-kit/issues/252)) ([a895b1e](https://github.com/boreale-labs/boreale-kit/commit/a895b1e43c0d038c5bf9c2285c6a876f2cd9cb27))
* **lantern:** say at once that a server is in maintenance ([#216](https://github.com/boreale-labs/boreale-kit/issues/216)) ([029eaaa](https://github.com/boreale-labs/boreale-kit/commit/029eaaa5437be1d9c3524caf3c8b6507aaf71632))
* **lantern:** tell the servers the app's language ([#198](https://github.com/boreale-labs/boreale-kit/issues/198)) ([621c28b](https://github.com/boreale-labs/boreale-kit/commit/621c28b79dc575f97ffbe8e3724327d10ce1bd8e))
* **looks:** end the first screens as soon as the last one closes ([#179](https://github.com/boreale-labs/boreale-kit/issues/179)) ([748d5f8](https://github.com/boreale-labs/boreale-kit/commit/748d5f859f835b02349d6a78a0dcd09c4525465e))
* **looks:** show the pictures whole when an app offers two looks ([#180](https://github.com/boreale-labs/boreale-kit/issues/180)) ([80e080c](https://github.com/boreale-labs/boreale-kit/commit/80e080c7497209b4e851fb0e57b1be7b83026a5c))
* **messages:** read older messages when the server forgot their place ([#201](https://github.com/boreale-labs/boreale-kit/issues/201)) ([0c655c6](https://github.com/boreale-labs/boreale-kit/commit/0c655c6cacef1941ebba12d7325e5cb8710d46e4))
* **package3:** stop asking for a restart when the running Atmosphère is the one on the card ([#205](https://github.com/boreale-labs/boreale-kit/issues/205)) ([5f0ba96](https://github.com/boreale-labs/boreale-kit/commit/5f0ba96acfdcafaa1d030ee42f753f21b5cb9645))
* **paths:** retry a save refused while the file is being read ([#236](https://github.com/boreale-labs/boreale-kit/issues/236)) ([2d83644](https://github.com/boreale-labs/boreale-kit/commit/2d83644d069c65c861256f92983106bba24668cc))
* **perf:** do not count the console's sleep as a freeze ([#124](https://github.com/boreale-labs/boreale-kit/issues/124)) ([c0c8c0d](https://github.com/boreale-labs/boreale-kit/commit/c0c8c0d9a239e4c04076c2d656a9cb3c4d2c1f67))
* **perf:** log how long a freeze lasted, and leave the system's screens out ([#137](https://github.com/boreale-labs/boreale-kit/issues/137)) ([54eb027](https://github.com/boreale-labs/boreale-kit/commit/54eb0271e95023070671ff901fc28b1c41bf32f9))
* **prefs:** compile the settings lines for the Switch ([#181](https://github.com/boreale-labs/boreale-kit/issues/181)) ([fb25888](https://github.com/boreale-labs/boreale-kit/commit/fb2588885de37ecb1c65a0944193baee453f694a))
* **privacy:** hide the console id in every name the link gives it ([#132](https://github.com/boreale-labs/boreale-kit/issues/132)) ([a048110](https://github.com/boreale-labs/boreale-kit/commit/a048110d774971f83466c08e6bd26934c7f11b1c))
* **release:** handle draft and immutable releases on the release page ([#217](https://github.com/boreale-labs/boreale-kit/issues/217)) ([64fd79d](https://github.com/boreale-labs/boreale-kit/commit/64fd79d60c13f83542333ed3071f9333a25ca870))
* **report:** keep the QR page's note clear of the numbers ([#131](https://github.com/boreale-labs/boreale-kit/issues/131)) ([2707a53](https://github.com/boreale-labs/boreale-kit/commit/2707a5348fda1b121164c148668003ba2417a46d))
* **rollback:** warn when the data moved, even before a step recorded it ([#256](https://github.com/boreale-labs/boreale-kit/issues/256)) ([5502288](https://github.com/boreale-labs/boreale-kit/commit/5502288f2c017916281075a3830f9a39f85c2aa6))
* **security:** resolve CodeQL alerts ([#110](https://github.com/boreale-labs/boreale-kit/issues/110)) ([6dce9d2](https://github.com/boreale-labs/boreale-kit/commit/6dce9d2057867a8e82703075be68477f28d78876))
* **servers:** ask the app before a companion is added or a server changed ([#220](https://github.com/boreale-labs/boreale-kit/issues/220)) ([d80612b](https://github.com/boreale-labs/boreale-kit/commit/d80612b62e63743bebba323b741cf746b713efd7))
* **servers:** open the conversation from a server page's Messages line ([#255](https://github.com/boreale-labs/boreale-kit/issues/255)) ([f8e4a8b](https://github.com/boreale-labs/boreale-kit/commit/f8e4a8b6ecd5dcdafaa1d39e5ffec03fadd226e4))
* **services:** keep the switches turned off when signing in to a server again ([#258](https://github.com/boreale-labs/boreale-kit/issues/258)) ([5122e9a](https://github.com/boreale-labs/boreale-kit/commit/5122e9acd2aa5b5f8e4b14e145a71be18e41551d))
* **sign-in:** keep the pairing code and say when access is suspended ([#225](https://github.com/boreale-labs/boreale-kit/issues/225)) ([a2b71df](https://github.com/boreale-labs/boreale-kit/commit/a2b71dfb9b06a9b8179d3714d635e46ec61a6dd2))
* **switch2:** leave the controller light alone, and name no Atmosphère there ([#210](https://github.com/boreale-labs/boreale-kit/issues/210)) ([ce12380](https://github.com/boreale-labs/boreale-kit/commit/ce12380001da5500f51cf4b522cbcefcb0303f86))
* **tests:** create the package3 test file owner-only ([#120](https://github.com/boreale-labs/boreale-kit/issues/120)) ([1424548](https://github.com/boreale-labs/boreale-kit/commit/142454876dde7103a49f1d271fe7265f99f99f9c))
* **tests:** make the host suites fail when a check fails ([#214](https://github.com/boreale-labs/boreale-kit/issues/214)) ([4c66ca0](https://github.com/boreale-labs/boreale-kit/commit/4c66ca05f6bf2f3471d8d09a3b02bf293caaf7d4))
* **tools:** fail when the screens could not be compared ([#135](https://github.com/boreale-labs/boreale-kit/issues/135)) ([b84c5d4](https://github.com/boreale-labs/boreale-kit/commit/b84c5d49d64fe683cb5c407f769067ff167fbd8c))
* **ui:** give the ＋ menu's rows room in the largest text ([#196](https://github.com/boreale-labs/boreale-kit/issues/196)) ([289f907](https://github.com/boreale-labs/boreale-kit/commit/289f9070ee7f3e5d05c0bd377c36ad5ce6215e18))
* **universe:** head the sites so Boréale's is not read as a homebrew here ([#228](https://github.com/boreale-labs/boreale-kit/issues/228)) ([012ed7a](https://github.com/boreale-labs/boreale-kit/commit/012ed7a387eb6a90d1f958252994f4232c46a2de))
* **update:** keep each console to its own release file ([#261](https://github.com/boreale-labs/boreale-kit/issues/261)) ([9f947e0](https://github.com/boreale-labs/boreale-kit/commit/9f947e0ac5479c0c0ad428431a1d886fc4757308))
* **update:** name the app's own .nro in Japanese and Chinese ([#148](https://github.com/boreale-labs/boreale-kit/issues/148)) ([54d38e7](https://github.com/boreale-labs/boreale-kit/commit/54d38e78b8236fc7ee50e65e880f2f2219bf73a7))


### ✨ Polish

* **component:** take the console probe from boreale-probe ([#209](https://github.com/boreale-labs/boreale-kit/issues/209)) ([ba0e33e](https://github.com/boreale-labs/boreale-kit/commit/ba0e33e84004ab71474a3fb674b84cf000cf462a))
* **festive:** draw the garland's lights from three bitmaps ([#105](https://github.com/boreale-labs/boreale-kit/issues/105)) ([bf55386](https://github.com/boreale-labs/boreale-kit/commit/bf55386fb951370a2fc5890a046a5967be93ad78))
* **festive:** paint the firs', tree's and lamps' lights from bitmaps ([#106](https://github.com/boreale-labs/boreale-kit/issues/106)) ([83ac74a](https://github.com/boreale-labs/boreale-kit/commit/83ac74a37f982eba0fb3989605f7c21514a2470b))
* **ui:** keep the decor's painting and the component files off the UI thread ([#184](https://github.com/boreale-labs/boreale-kit/issues/184)) ([8a07b59](https://github.com/boreale-labs/boreale-kit/commit/8a07b5977f7cfc6f2274a72bbb1cba499b8d9928))


### 🧰 Other

* **aurore:** take stb from its fork, through Aurore ([#153](https://github.com/boreale-labs/boreale-kit/issues/153)) ([0f94852](https://github.com/boreale-labs/boreale-kit/commit/0f948520e97f00ff16081d9ef2bcc13eda770763))
* **deps:** bump Aurore and boreale-link for two Switch fixes ([#262](https://github.com/boreale-labs/boreale-kit/issues/262)) ([762f2d3](https://github.com/boreale-labs/boreale-kit/commit/762f2d391661953687f211f76904565e990a4976))
* **deps:** bump Aurore to 75006de ([#234](https://github.com/boreale-labs/boreale-kit/issues/234)) ([ec25b97](https://github.com/boreale-labs/boreale-kit/commit/ec25b97d0253789d92c07a4a57a10b2508885a31))
* **deps:** bump the three libraries and move the Switch build to GCC 16 ([#259](https://github.com/boreale-labs/boreale-kit/issues/259)) ([e401273](https://github.com/boreale-labs/boreale-kit/commit/e401273c667c84fb6a20de829b7df07779c3df00))
* **release:** check that boreale-link is on a release tag too ([#146](https://github.com/boreale-labs/boreale-kit/issues/146)) ([bd4efb0](https://github.com/boreale-labs/boreale-kit/commit/bd4efb08dab115138de3aca2b8eda574a1b8a589))


### 🧪 Tests

* **secret_box:** keep the shared-box check out of the repository ([#155](https://github.com/boreale-labs/boreale-kit/issues/155)) ([7b010da](https://github.com/boreale-labs/boreale-kit/commit/7b010da6d9b7683aa25c9beacb77464a4969e126))


### 📚 Documentation

* **readme:** plain technical terms, with the layout of the sources ([#177](https://github.com/boreale-labs/boreale-kit/issues/177)) ([c2e6042](https://github.com/boreale-labs/boreale-kit/commit/c2e604270b5017211b01730eacea1c649db5fdf3))
* **readme:** say what the kit saves an app, the details apart ([#175](https://github.com/boreale-labs/boreale-kit/issues/175)) ([b1ffdee](https://github.com/boreale-labs/boreale-kit/commit/b1ffdeeebf71b5bc70e0c7ac07b49236da9e0d17))

## [0.7.0](https://github.com/boreale-labs/boreale-kit/compare/v0.6.0...v0.7.0) (2026-12-15)


### 🚀 Features

* **about:** show RC #n on the version line of a release PR build ([#72](https://github.com/boreale-labs/boreale-kit/issues/72)) ([a3d0c99](https://github.com/boreale-labs/boreale-kit/commit/a3d0c99c9a30011429fabf18fb2fc7b3266a00bc))
* **clock:** share the time server picker and the agent's copy of it ([#87](https://github.com/boreale-labs/boreale-kit/issues/87)) ([92d6a62](https://github.com/boreale-labs/boreale-kit/commit/92d6a62efbe6c42c004b4841be0afceaee01b8b8))
* **dev:** add the Build reading to dev_rows ([#74](https://github.com/boreale-labs/boreale-kit/issues/74)) ([a154a39](https://github.com/boreale-labs/boreale-kit/commit/a154a398d5e4e9461b8e5db320b7fafb3094e067))
* **diagnostics:** add a caches section to the report ([#60](https://github.com/boreale-labs/boreale-kit/issues/60)) ([ec974a6](https://github.com/boreale-labs/boreale-kit/commit/ec974a6eee51a42e39316331c621cd32c5e422e9))
* **festive:** a winter village along the bottom edge ([#51](https://github.com/boreale-labs/boreale-kit/issues/51)) ([484d614](https://github.com/boreale-labs/boreale-kit/commit/484d6146146facdd6772b23cfe32db8fa0797018))
* **festive:** fade the bottom frieze in from its top ([#53](https://github.com/boreale-labs/boreale-kit/issues/53)) ([95aba37](https://github.com/boreale-labs/boreale-kit/commit/95aba379333d9f3b9e5345b3fa74b23c94794141))
* **festive:** the seasonal decor switch in the quick settings ([#52](https://github.com/boreale-labs/boreale-kit/issues/52)) ([f0c3aa9](https://github.com/boreale-labs/boreale-kit/commit/f0c3aa9fec88a478eef994737f051ffa5515e052))
* **festive:** the village under the screens, clear of the hints ([#55](https://github.com/boreale-labs/boreale-kit/issues/55)) ([58bc231](https://github.com/boreale-labs/boreale-kit/commit/58bc23183cff5d12356e526a62e1ff1d0715f4f9))
* **frame-stats:** count frames drawn and skipped without cutting redraw on demand ([#78](https://github.com/boreale-labs/boreale-kit/issues/78)) ([565486e](https://github.com/boreale-labs/boreale-kit/commit/565486e691d28a899c8299a0590877bc282062a8))
* **http:** conditional requests with ETag ([#62](https://github.com/boreale-labs/boreale-kit/issues/62)) ([06ade37](https://github.com/boreale-labs/boreale-kit/commit/06ade37b35386689601f26222176739c108e3952))
* **journal:** shared terminal journal screen and logs settings ([#61](https://github.com/boreale-labs/boreale-kit/issues/61)) ([3c8a733](https://github.com/boreale-labs/boreale-kit/commit/3c8a733c9158588921db0bd15c4d91dd248ee149))
* **log:** add levels, common line format and rotation to the session journal ([#58](https://github.com/boreale-labs/boreale-kit/issues/58)) ([8d1a23a](https://github.com/boreale-labs/boreale-kit/commit/8d1a23a5a470bfff1908e54f1e682986abe5d57f))
* **log:** feed the journal through Aurore's Logger sink ([#70](https://github.com/boreale-labs/boreale-kit/issues/70)) ([9d99a44](https://github.com/boreale-labs/boreale-kit/commit/9d99a447e92542f0020449f59344829ae833d10c))
* **log:** five journal levels and detailed Debug and Verbose lines ([#59](https://github.com/boreale-labs/boreale-kit/issues/59)) ([6305d18](https://github.com/boreale-labs/boreale-kit/commit/6305d1827249861fbc4964b273c0844db5694b2e))
* **log:** share the whole journal file, filtered or not ([#85](https://github.com/boreale-labs/boreale-kit/issues/85)) ([c91e90f](https://github.com/boreale-labs/boreale-kit/commit/c91e90f2fab45dc0414e34911d14ca8bb7871282))
* **log:** time the Journal screen opening and bump Aurore and boreale-link ([#86](https://github.com/boreale-labs/boreale-kit/issues/86)) ([8b379fe](https://github.com/boreale-labs/boreale-kit/commit/8b379fe7d7880f05b65ff2ad5d30b2579d43c9dc))
* **perf:** build the diagnostic report off the UI thread and time its steps ([#81](https://github.com/boreale-labs/boreale-kit/issues/81)) ([7937e7c](https://github.com/boreale-labs/boreale-kit/commit/7937e7c9aa2228337ca2d1290655e4b56a30648f))
* **perf:** count UI thread freezes in the diagnostic report ([#80](https://github.com/boreale-labs/boreale-kit/issues/80)) ([fa12888](https://github.com/boreale-labs/boreale-kit/commit/fa1288860793df77c908af53945321d0796f56dd))
* **perf:** profile nested scopes, stalls and freezes in developer mode ([#57](https://github.com/boreale-labs/boreale-kit/issues/57)) ([d2e012a](https://github.com/boreale-labs/boreale-kit/commit/d2e012a7010661c750e34f80d793cfb3f7bbe35f))
* **restore:** partial restore screen shared by the apps ([#90](https://github.com/boreale-labs/boreale-kit/issues/90)) ([eab1206](https://github.com/boreale-labs/boreale-kit/commit/eab12060ed7ca6773301fe832daaa4f67959ff4f))
* **ui:** show a chevron on lines that open a screen ([#54](https://github.com/boreale-labs/boreale-kit/issues/54)) ([42f1cb5](https://github.com/boreale-labs/boreale-kit/commit/42f1cb54899d74a697a777cac226300c8fbc464f))
* **view:** shared About parts and the developer-mode presses ([#65](https://github.com/boreale-labs/boreale-kit/issues/65)) ([6361b80](https://github.com/boreale-labs/boreale-kit/commit/6361b80b50bbc432858402c21c098eb383e3a128))
* **view:** shared general preferences rows ([#66](https://github.com/boreale-labs/boreale-kit/issues/66)) ([22fc20f](https://github.com/boreale-labs/boreale-kit/commit/22fc20fb810fc0a724bd6bb5015d92b97edef76f))
* **view:** shared help and developer rows ([#64](https://github.com/boreale-labs/boreale-kit/issues/64)) ([2696687](https://github.com/boreale-labs/boreale-kit/commit/2696687ae0a0538dac34ad46326042a74280ae05))
* **view:** shared updates rows for About ([#63](https://github.com/boreale-labs/boreale-kit/issues/63)) ([dc7023c](https://github.com/boreale-labs/boreale-kit/commit/dc7023c3f911a3cffea023b1e118e4fccf75d998))


### 🐞 Bug Fixes

* **activity:** drop the journal unused remembered source ([#68](https://github.com/boreale-labs/boreale-kit/issues/68)) ([84a9755](https://github.com/boreale-labs/boreale-kit/commit/84a97559e79a1e1a88179e41ca8fc0922979d232))
* **dev-builds:** list the build of every open pull request ([#97](https://github.com/boreale-labs/boreale-kit/issues/97)) ([dd30195](https://github.com/boreale-labs/boreale-kit/commit/dd301958b1daffce26c990c51c7f936593aae389))
* **diagnostic:** rename the report loop variable that shadows a parameter ([#83](https://github.com/boreale-labs/boreale-kit/issues/83)) ([69f6f4d](https://github.com/boreale-labs/boreale-kit/commit/69f6f4dc263b83cace7dfa249f83aa307322214d))
* **log:** open the journal on every level so Debug and Verbose lines are exported ([#84](https://github.com/boreale-labs/boreale-kit/issues/84)) ([3c70926](https://github.com/boreale-labs/boreale-kit/commit/3c70926b79470880cd4b9af65a310ff7c4ba3198))
* **log:** route multi-word prefixes in the journal sink ([#71](https://github.com/boreale-labs/boreale-kit/issues/71)) ([51de0a7](https://github.com/boreale-labs/boreale-kit/commit/51de0a75bd38c361f8ad7cad26de22aa1e35b5b8))
* **restore:** stop the partial restore lambda shadowing plan ([#91](https://github.com/boreale-labs/boreale-kit/issues/91)) ([d481bb6](https://github.com/boreale-labs/boreale-kit/commit/d481bb601563400755e11a110b11d0420e78cb93))
* **ui:** stop the journal flush from tracing itself ([#69](https://github.com/boreale-labs/boreale-kit/issues/69)) ([cf0e842](https://github.com/boreale-labs/boreale-kit/commit/cf0e8426edd4a32ee1d1d2102c851af32e7d2902))
* **view:** journal list crash on reload ([#67](https://github.com/boreale-labs/boreale-kit/issues/67)) ([0f646cf](https://github.com/boreale-labs/boreale-kit/commit/0f646cf15fcaf7e55b76e69e7eb6a3210aa9b765))


### ✨ Polish

* :Timed and perf::record do nothing until the app turns them on, which frame_stats_flow::apply() does from developer mode: no clock read, lock or entry outside it. The diagnostic report says so instead of listing no timings. ([05d7e75](https://github.com/boreale-labs/boreale-kit/commit/05d7e754d359a267b4ced92855dfc933c26549c2))
* **dev-builds:** list the development builds faster ([#79](https://github.com/boreale-labs/boreale-kit/issues/79)) ([d646615](https://github.com/boreale-labs/boreale-kit/commit/d64661565d79c9750939a6ca00e219f4fa96a256))
* **diagnostics:** time the screens only in developer mode ([#56](https://github.com/boreale-labs/boreale-kit/issues/56)) ([05d7e75](https://github.com/boreale-labs/boreale-kit/commit/05d7e754d359a267b4ced92855dfc933c26549c2))
* **festive:** paint the Christmas frieze once into a bitmap and move the lights less ([#82](https://github.com/boreale-labs/boreale-kit/issues/82)) ([0c42d12](https://github.com/boreale-labs/boreale-kit/commit/0c42d12fa5dcdfdf589c0b90437d4a7be0f8d8de))


### 🧰 Other

* **deps:** bump library/aurore from 77328a4 to 3bfef65 ([#95](https://github.com/boreale-labs/boreale-kit/issues/95)) ([eb222ec](https://github.com/boreale-labs/boreale-kit/commit/eb222ecbcd7202ed0c8724d3fac79a42b770b1c9))
* **deps:** bump library/boreale-link from ac2c914 to 1ef51f9 ([#96](https://github.com/boreale-labs/boreale-kit/issues/96)) ([a15721a](https://github.com/boreale-labs/boreale-kit/commit/a15721aff8abe2c5b0770cbc2fc64a67d3e94842))
* **deps:** check submodule pins daily ([#73](https://github.com/boreale-labs/boreale-kit/issues/73)) ([8c1bfee](https://github.com/boreale-labs/boreale-kit/commit/8c1bfeeaa5ea1784c2bb3821cdc2370acde4d690))
* **deps:** pin Aurore v1.4.0 and boreale-link v0.3.0 ([#100](https://github.com/boreale-labs/boreale-kit/issues/100)) ([b751d23](https://github.com/boreale-labs/boreale-kit/commit/b751d23cd06c2c874eba1233f312b9492e1f5c34))
* **repo:** point repository references to boreale-labs ([#89](https://github.com/boreale-labs/boreale-kit/issues/89)) ([2e67d8c](https://github.com/boreale-labs/boreale-kit/commit/2e67d8c1e76eeaafd1e35d78df02634cad389d66))


### 📚 Documentation

* **readme:** align the README on the shared template ([#88](https://github.com/boreale-labs/boreale-kit/issues/88)) ([fd06427](https://github.com/boreale-labs/boreale-kit/commit/fd064276984fae3d656bcdf87461ec36bed1efaf))

## 0.6.0 (2026-12-01)

### 🚀 Features

* **diagnostics:** attach the newest crash file to the report (boreale-kit#42)
* **settings:** default visual effects to full (boreale-kit#43)
* **festive:** snow and a sleigh over the firs (boreale-kit#44)
* **festive:** more flights and falling gifts on 24 and 25 December (boreale-kit#45)
* **festive:** snow on the firs and twinkling stars on dark screens (boreale-kit#46)
* **festive:** a Seasonal decor setting (boreale-kit#47)
* **festive:** Halloween and Lunar New Year decor (boreale-kit#48)

### 🐞 Bug Fixes

* **ui:** show the app name in the What's new title (boreale-kit#41)

## 0.5.0 (2026-11-30)

### 🚀 Features

* **sysmodule:** install, update with a rollback and remove an app's sysmodules (boreale-kit#21)
* **sysmodule:** the update flow of a resident sysmodule, with a rollback (boreale-kit#22)
* **bell:** the registry file carries the app's publish setting (boreale-kit#23)
* **sysmodule:** the console's process control for a sysmodule, with its simulator (boreale-kit#24)
* **agent:** the shared agent's screen and flow, for any Boréale app that carries it (boreale-kit#25)
* **link:** the broker settings screen, for any Boréale app (boreale-kit#26)
* **agent:** the agent flow takes an app's own way to make it leave and to see it answer (boreale-kit#27)
* **agent:** take the agent from boreale-link's latest release (boreale-kit#29)
* **ui:** Christmas garland and firs drawn over the screens (boreale-kit#38)

### 🐞 Bug Fixes

* **agent:** the no-answer text is a reason, not a sentence (boreale-kit#28)
* **link:** turn TLS on when the broker port is set to 8883 (boreale-kit#30)

### 🧰 Other

* **github:** new pull request template layout (boreale-kit#31)
* **aurore:** bump submodule to v1.2.0 (boreale-kit#32)
* **deps:** bump aurore to v1.2.1 and rename make_help_tab to make_dev_tab (boreale-kit#36)
* **deps:** point submodules at boreale-link v0.1.0 and Aurore v1.3.0 (boreale-kit#39)

## 0.4.0 (2026-11-13)

### 🚀 Features

* **action:** the registry of the Boréale apps, the shared bell and the shared look, which the apps had twice (boreale-kit#12)
* **update:** keep the app's entry in sphaira's GitHub menu (boreale-kit#14)
* **http:** ask for compressed answers when they are kept in memory: several times fewer bytes for a JSON, files and ranges left as they are (boreale-kit#19)

### 🐞 Bug Fixes

* **crypto:** one OK button and translated texts for the encryption screens (boreale-kit#13)

### 🔧 Build

* **ci:** fail when `library/aurore` points at a commit that is no release tag (boreale-kit#15)

## 0.3.0 (2026-11-06)

### 🚀 Features

* **kit:** the screens and flows PlayShelf and PlayGuard had twice, now shared: `ui/`, `view/`, `activity/` and `action/` (update, rollback, cleanup, crypto, dev builds, support, upload, diagnostic, changelog, what's new, funding, release notes, error hints), with `ui::app_hooks` and `rollback_flow::hooks()` for what differs per app (boreale-kit#10)
* **kit:** `kit_text.hpp` and `kit_settings.hpp`, the string helper and the `Settings` base struct, plus the kit string catalogs in 15 languages, overridable per app under `<app id>/kit/<key>` (boreale-kit#10)

### 🔧 Build

* **ci:** `tools/check_resources.py` checks the catalogs and runs in CI (boreale-kit#10)

## 0.2.0 (2026-11-06)

### 🚀 Features

* **sim:** let an app give the simulated user clock, `sim_local_time_set_now()` (boreale-kit#8)

## 0.1.0 (2026-11-06)

First release: the foundations of the kit.

### 🚀 Features

* **kit:** `util/`, `core/` and `sim/` with their host tests, taken from PlayShelf and PlayGuard (the superset of the two), and `kit_app.hpp`, the contract with the app (boreale-kit#4)

### 🔧 Build

* **ci:** the repository's tests, CI, layer rules and release-please (boreale-kit#3)
