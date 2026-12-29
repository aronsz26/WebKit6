# websites

Safari with WebKit6 (several development builds starting with t134) on iPhone 5 (iOS 6.1.4) and iPhone 4S (iOS 6.1.3) over Wi-Fi, 2026-12-28 to 2026-12-29. Sample size: 1,000 websites.

## result

| | iPhone 5 | iPhone 4S |
|---|---|---|
| works: content detected or confirmed manually | 932 | 920 |
| second try: content detected after a retry or script prompt | 12 | 21 |
| blocked: apparent access restriction | 3 | 5 |
| unclear: inconclusive result | 7 | 17 |
| robot check: apparent security check | 26 | 22 |
| site error: server error message detected | 2 | 2 |
| page error: page error message detected | 4 | 1 |
| empty: little or no content detected | 8 | 7 |
| froze: no response before timeout | 2 | 0 |
| dialog: a page dialog interrupted the test | 1 | 1 |
| closed: Safari closed during the test | 3 | 4 |
| tested | 1000 | 1000 |

Timeout logs covered 6 sites on iPhone 5 and 6 on iPhone 4S. A timeout can also occur during a dialog or an interrupted attempt.

## speed

Median and 90th percentile for sites marked works. Each metric uses only available measurements.

| | iPhone 5 | iPhone 4S |
|---|---|---|
| first contentful paint | 2.1 s, p90 5.2 s | 2.7 s, p90 5.7 s |
| end of load event | 5.1 s, p90 11.0 s | 5.7 s, p90 11.4 s |
| scrolling, median | 60 fps | 60 fps |

Scrolling uses the average logged frame rate for each measured swipe. Parts of the page may briefly stay white.

## against Apple's engine

Two simple pages of our own, a long text and a list, that look the same in both engines. Median of three rounds, taking turns, December 29, 2026. Results may differ on other pages.

| | iPhone 5: Apple | WebKit6 | iPhone 4S: Apple | WebKit6 |
|---|---|---|---|---|
| loading the text | 0.46 s | 0.56 s | 0.52 s | 1.50 s |
| loading the list | 0.41 s | 0.51 s | 0.48 s | 0.65 s |
| scrolling | 60 fps | 60 fps | 60 fps | 58 to 60 fps |
| processor, fast swipes | 10 to 12 % | 13 to 16 % | 13 to 14 % | 20 to 25 % |
| processor, slow drag | 10 % | 12 to 13 % | 12 to 13 % | 16 % |
| memory really taken | 20 to 30 MB | 24 to 40 MB | 19 to 30 MB | 30 to 40 MB |

## how it was tested

A Mac opened pages on both phones and tried scrolling, rejecting cookies and using selected controls where possible. Some results were reviewed using screenshots.

"works" means the test found content or a reviewer confirmed it. The test did not verify every feature, sign in or solve security challenges.

The sample came from the Tranco list of 2026-12-25 (ZZ79G), in rank order, with manual and automatic exclusions.

## site results

Time is first contentful paint where available for sites marked works.

| nr | site | iPhone 5 | time | iPhone 4S | time |
|---|---|---|---|---|---|
| 1 | google.com | works | 1.2 s | works | 1.6 s |
| 2 | cloudflare.com | works | 2.1 s | works | 2.1 s |
| 3 | facebook.com | works | 4.5 s | works | 7.2 s |
| 4 | youtube.com | works | 2.9 s | works |  |
| 5 | apple.com | works | 1.1 s | works | 1.9 s |
| 6 | instagram.com | works | 3.6 s | works | 9.1 s |
| 7 | microsoft.com | works | 10.4 s | works | 15.1 s |
| 8 | linkedin.com | works | 2.7 s | works | 2.1 s |
| 9 | mail.ru | works | 3.8 s | works | 2.9 s |
| 10 | amazon.com | works | 3.7 s | works | 2.5 s |
| 11 | github.com | works | 5.7 s | works | 6.9 s |
| 12 | wikipedia.org | works | 1.7 s | works | 2.0 s |
| 13 | netflix.com | works | 2.9 s | works | 2.6 s |
| 14 | office.com | works | 2.3 s | works | 5.6 s |
| 15 | x.com | works | 8.1 s | works | 2.5 s |
| 16 | bing.com | works | 1.7 s | works | 1.3 s |
| 17 | pinterest.com | works | 7.3 s | works | 3.2 s |
| 18 | zoom.us | works | 2.7 s | works | 3.2 s |
| 19 | whatsapp.com | works | 2.3 s | empty |  |
| 20 | icloud.com | works | 3.9 s | page error |  |
| 21 | tiktok.com | works | 2.7 s | empty |  |
| 22 | wordpress.org | works | 2.5 s | works | 2.8 s |
| 23 | adobe.com | works | 9.0 s | works | 9.3 s |
| 24 | yahoo.com | works | 2.6 s | works | 2.9 s |
| 25 | opera.com | works | 1.8 s | works | 2.0 s |
| 26 | spotify.com | works | 1.8 s | works | 2.4 s |
| 27 | roblox.com | unclear |  | empty |  |
| 28 | baidu.com | works | 6.8 s | works | 5.6 s |
| 29 | vimeo.com | works | 4.4 s | works | 3.8 s |
| 30 | qq.com | works | 3.3 s | works | 1.9 s |
| 31 | epicgames.com | robot check |  | robot check |  |
| 32 | mozilla.org | works | 1.6 s | works | 2.0 s |
| 33 | nginx.org | works | 1.3 s | works | 0.7 s |
| 34 | blogspot.com | works | 1.5 s | works | 2.0 s |
| 35 | intuit.com | works | 7.1 s | works | 9.5 s |
| 36 | chatgpt.com | works | 0.7 s | works | 1.3 s |
| 37 | wordpress.com | works | 1.5 s | works | 1.9 s |
| 38 | europa.eu | works | 0.9 s | works | 1.9 s |
| 39 | yandex.ru | empty |  | works | 1.3 s |
| 40 | reddit.com | works | 1.2 s | works | 1.5 s |
| 41 | bit.ly | works | 2.0 s | works | 2.8 s |
| 42 | openai.com | robot check |  | robot check |  |
| 43 | msn.com | works | 1.7 s | works | 3.5 s |
| 44 | webex.com | works | 3.6 s | works | 3.4 s |
| 45 | samsung.com | works | 4.7 s | second try |  |
| 46 | android.com | works | 2.1 s | works | 3.1 s |
| 47 | nih.gov | works | 2.5 s | works | 2.7 s |
| 48 | t-online.de | works | 2.3 s | second try, timeout logged |  |
| 49 | dropbox.com | works | 9.0 s | works | 9.8 s |
| 50 | apache.org | works | 1.1 s | works | 1.9 s |
| 51 | shopify.com | works | 1.2 s | works | 3.0 s |
| 52 | archive.org | works | 3.2 s | works | 6.8 s |
| 53 | outlook.com | works | 5.1 s | works | 9.3 s |
| 54 | cnn.com | second try |  | works | 4.8 s |
| 55 | tumblr.com | works | 7.7 s | second try |  |
| 56 | telegram.org | works | 3.6 s | works | 2.2 s |
| 57 | vk.com | empty |  | works | 11.1 s |
| 58 | ubuntu.com | second try |  | works | 2.9 s |
| 59 | creativecommons.org | works | 3.3 s | works | 4.6 s |
| 60 | nytimes.com | works | 2.1 s | second try |  |
| 61 | snapchat.com | works | 2.2 s | works | 1.7 s |
| 62 | w3.org | works | 1.1 s | works | 1.2 s |
| 63 | paypal.com | works | 2.1 s | works | 3.5 s |
| 64 | gravatar.com | works | 1.6 s | works | 2.8 s |
| 65 | discord.com | works | 3.3 s | works | 6.3 s |
| 66 | flickr.com | works | 1.2 s | works | 6.3 s |
| 67 | mts.ru | works | 3.4 s | works | 3.4 s |
| 68 | mobile.de | works | 2.7 s | works | 4.6 s |
| 69 | theguardian.com | works | 2.8 s | works | 3.4 s |
| 70 | soundcloud.com | works | 2.9 s | works | 2.7 s |
| 71 | wikimedia.org | works | 1.1 s | works | 1.6 s |
| 72 | max.com | works | 1.1 s | works | 1.5 s |
| 73 | ebay.com | works | 2.8 s | works | 3.5 s |
| 74 | medium.com | robot check |  | robot check |  |
| 75 | kaspersky.com | works | 4.2 s | works | 4.5 s |
| 76 | unity3d.com | works | 1.4 s | works | 1.5 s |
| 77 | roku.com | works | 2.2 s | works | 3.1 s |
| 78 | sciencedirect.com | robot check |  | robot check |  |
| 79 | nist.gov | works | 2.8 s | works | 3.3 s |
| 80 | oracle.com | works | 2.2 s | works | 2.3 s |
| 81 | bbc.com | works | 0.8 s | works | 1.9 s |
| 82 | godaddy.com | second try |  | works | 4.2 s |
| 83 | weather.com | works | 1.7 s | works | 1.5 s |
| 84 | stripe.com | works | 2.1 s | works | 3.4 s |
| 85 | comcast.net | works | 5.0 s | works | 5.4 s |
| 86 | mit.edu | works | 2.1 s | works | 2.0 s |
| 87 | anthropic.com | works | 2.0 s | works | 3.8 s |
| 88 | forbes.com | second try |  | works | 3.1 s |
| 89 | xiaomi.com | second try, timeout logged |  | second try |  |
| 90 | cisco.com | works | 8.2 s | works | 5.2 s |
| 91 | twitch.tv | froze, timeout logged |  | second try |  |
| 92 | sourceforge.net | works | 1.8 s | works | 4.7 s |
| 93 | researchgate.net | blocked |  | blocked |  |
| 94 | namecheap.com | robot check |  | robot check |  |
| 95 | who.int | works | 2.9 s | second try |  |
| 96 | brave.com | works | 2.6 s | works | 2.8 s |
| 97 | linktr.ee | works | 1.1 s | works | 3.5 s |
| 98 | imdb.com | works | 3.0 s | works | 4.0 s |
| 99 | salesforce.com | works | 5.4 s | works | 7.6 s |
| 100 | zendesk.com | works | 0.3 s | works | 3.2 s |
| 101 | canva.com | robot check |  | robot check |  |
| 102 | nature.com | site error |  | site error |  |
| 103 | ibm.com | works | 7.4 s | works | 9.0 s |
| 104 | www.gov.uk | works | 1.5 s | works | 1.2 s |
| 105 | slack.com | works | 2.3 s | works | 5.1 s |
| 106 | ozon.ru | robot check |  | robot check |  |
| 107 | hp.com | works | 4.3 s | works | 3.0 s |
| 108 | steampowered.com | works | 5.3 s | works | 4.6 s |
| 109 | reuters.com | works | 1.5 s | works | 2.8 s |
| 110 | avast.com | works | 1.6 s | works | 2.1 s |
| 111 | booking.com | works | 2.9 s | works | 2.4 s |
| 112 | hubspot.com | works | 7.4 s | works | 6.7 s |
| 113 | springer.com | site error |  | site error |  |
| 114 | wsj.com | works | 5.0 s | works | 8.0 s |
| 115 | wps.com | works | 5.8 s | works | 3.9 s |
| 116 | claude.ai | robot check |  | robot check |  |
| 117 | grammarly.com | works | 4.7 s | works | 9.1 s |
| 118 | wiley.com | works | 4.3 s | works | 9.5 s |
| 119 | tinyurl.com | works | 0.7 s | second try |  |
| 120 | weibo.com | works | 2.0 s | second try |  |
| 121 | php.net | works | 2.0 s | works | 1.7 s |
| 122 | debian.org | works | 7.9 s | works | 3.8 s |
| 123 | teamviewer.com | works | 3.7 s | works | 3.6 s |
| 124 | nvidia.com | works | 13.6 s | works | 5.5 s |
| 125 | espn.com | works | 7.9 s | closed |  |
| 126 | trustpilot.com | robot check |  | robot check |  |
| 127 | harvard.edu | works | 2.7 s | works | 4.3 s |
| 128 | cdc.gov | works | 2.9 s | works | 1.7 s |
| 129 | autodesk.com | unclear |  | works | 4.4 s |
| 130 | tp-link.com | works | 4.6 s | works | 1.9 s |
| 131 | gnu.org | works | 4.4 s | works | 3.1 s |
| 132 | bilibili.com | works | 8.3 s | blocked |  |
| 133 | ok.ru | unclear |  | works | 4.5 s |
| 134 | etsy.com | works | 2.6 s | works | 2.6 s |
| 135 | ea.com | closed |  | works | 2.7 s |
| 136 | naver.com | works | 5.1 s | works | 6.0 s |
| 137 | tradingview.com | second try, timeout logged |  | works | 4.7 s |
| 138 | dell.com | second try |  | works | 3.4 s |
| 139 | un.org | works | 2.4 s | works | 2.7 s |
| 140 | weebly.com | works | 2.1 s | works | 2.5 s |
| 141 | nasa.gov | works | 2.1 s | works | 3.3 s |
| 142 | globo.com | works | 22.7 s | works | 5.6 s |
| 143 | bsky.app | works | 7.2 s | second try |  |
| 144 | stanford.edu | second try |  | works | 4.5 s |
| 145 | openstreetmap.org | works | 2.2 s | works | 2.5 s |
| 146 | cnbc.com | works | 2.5 s | works | 4.5 s |
| 147 | sina.com.cn | works | 20.9 s | works | 6.9 s |
| 148 | bloomberg.com | works | 4.5 s | works | 7.5 s |
| 149 | gitlab.com | works | 1.6 s | works | 2.2 s |
| 150 | arxiv.org | works | 1.3 s | works | 1.1 s |
| 151 | 163.com | works | 6.2 s | works | 5.7 s |
| 152 | indeed.com | robot check |  | robot check |  |
| 153 | issuu.com | works | 0.8 s | works | 1.2 s |
| 154 | line.me | works | 3.2 s | works | 3.6 s |
| 155 | unsplash.com | works | 0.9 s | works | 1.3 s |
| 156 | washingtonpost.com | works | 1.7 s | works | 3.3 s |
| 157 | substack.com | works | 1.7 s | works | 3.0 s |
| 158 | steamcommunity.com | works | 2.1 s | works | 2.5 s |
| 159 | alibaba.com | works | 3.3 s | works | 3.5 s |
| 160 | go.com | works | 3.9 s | works | 4.2 s |
| 161 | calendly.com | works | 1.2 s | works | 1.8 s |
| 162 | duolingo.com | works | 4.7 s | works | 6.7 s |
| 163 | temu.com | works | 0.7 s | works | 0.9 s |
| 164 | mcafee.com | works | 3.3 s | works | 4.9 s |
| 165 | intel.com | works | 2.8 s | works | 3.8 s |
| 166 | trendmicro.com | works | 3.1 s | works | 6.4 s |
| 167 | drom.ru | works | 3.2 s | works | 7.0 s |
| 168 | yahoo.co.jp | works | 7.4 s | works | 8.8 s |
| 169 | taobao.com | works | 2.5 s | works | 3.9 s |
| 170 | dailymotion.com | works | 11.0 s | unclear |  |
| 171 | aliexpress.com | works | 3.1 s | works | 3.1 s |
| 172 | speedtest.net | works | 4.4 s | works | 3.3 s |
| 173 | playstation.com | works | 3.6 s | works | 5.0 s |
| 174 | huawei.com | works | 4.7 s | works | 6.9 s |
| 175 | pixabay.com | robot check |  | works | 2.6 s |
| 176 | walmart.com | works | 4.0 s | works | 12.0 s |
| 177 | ietf.org | works | 1.0 s | works | 1.8 s |
| 178 | supercell.com | works | 1.7 s | works | 0.9 s |
| 179 | scribd.com | works | 2.2 s | works | 2.0 s |
| 180 | businessinsider.com | works | 2.4 s | works | 2.3 s |
| 181 | meta.com | works | 4.3 s | works | 4.5 s |
| 182 | duckduckgo.com | works | 0.9 s | works | 1.7 s |
| 183 | npr.org | works | 1.7 s | works | 2.7 s |
| 184 | aol.com | works | 3.9 s | works | 4.5 s |
| 185 | goodreads.com | works | 3.2 s | works | 2.7 s |
| 186 | foxnews.com | works | 2.6 s | works | 3.3 s |
| 187 | docker.com | works | 2.1 s | works | 8.2 s |
| 188 | quora.com | robot check |  | robot check |  |
| 189 | indiatimes.com | works | 2.9 s | works | 3.2 s |
| 190 | cbsnews.com | works | 1.6 s | works | 3.1 s |
| 191 | cornell.edu | works | 2.8 s | works | 3.4 s |
| 192 | statista.com | works | 3.8 s | works | 3.3 s |
| 193 | capcut.com | works | 2.1 s | works | 1.9 s |
| 194 | eventbrite.com | works | 2.3 s | works | 3.8 s |
| 195 | mega.co.nz | works | 1.3 s | works | 1.9 s |
| 196 | threads.com | works | 2.7 s | works | 4.9 s |
| 197 | atlassian.com | works | 3.0 s | works | 4.3 s |
| 198 | ca.gov | works | 2.9 s | works | 3.9 s |
| 199 | mysql.com | works | 3.8 s | works | 4.2 s |
| 200 | eset.com | works | 1.8 s | works | 3.3 s |
| 201 | shopee.com.br | works | 6.8 s | empty |  |
| 202 | shein.com | works | 2.9 s | works | 4.5 s |
| 203 | apnews.com | robot check |  | robot check |  |
| 204 | tandfonline.com | robot check |  | robot check |  |
| 205 | dailymail.com | works | 2.5 s | works | 4.2 s |
| 206 | fandom.com | robot check |  | robot check |  |
| 207 | uol.com.br | works | 3.5 s | works | 4.2 s |
| 208 | wired.com | works | 2.3 s | works | 3.4 s |
| 209 | rakuten.co.jp | works | 2.5 s | unclear |  |
| 210 | deviantart.com | works | 3.6 s | works | 3.9 s |
| 211 | noaa.gov | works | 5.9 s | works | 4.4 s |
| 212 | iso.org | robot check |  | robot check |  |
| 213 | ft.com | robot check |  | robot check |  |
| 214 | stackoverflow.com | works |  | works | 8.1 s |
| 215 | unesco.org | works | 3.9 s | works | 3.8 s |
| 216 | ieee.org | works | 2.7 s | works | 3.7 s |
| 217 | techcrunch.com | works | 2.4 s | works | 2.7 s |
| 218 | mdpi.com | works | 4.0 s | works | 6.0 s |
| 219 | behance.net | works | 2.3 s | works | 2.7 s |
| 220 | slideshare.net | works | 2.2 s | works | 1.9 s |
| 221 | tripadvisor.com | robot check |  | works |  |
| 222 | sagepub.com | robot check |  | robot check |  |
| 223 | time.com | works | 1.4 s | works | 2.6 s |
| 224 | jquery.com | works | 1.6 s | works | 0.9 s |
| 225 | fast.com | works | 0.5 s | closed |  |
| 226 | target.com | closed |  | works | 4.0 s |
| 227 | wix.com | works | 3.2 s | works | 4.2 s |
| 228 | avito.ru | works | 1.7 s | works | 2.2 s |
| 229 | box.com | works | 7.0 s | works | 7.1 s |
| 230 | digitalocean.com | works | 1.3 s | works | 2.0 s |
| 231 | fda.gov | works | 1.6 s | works | 2.9 s |
| 232 | nbcnews.com | works | 3.7 s | works | 4.8 s |
| 233 | ups.com | works | 9.9 s | works | 3.5 s |
| 234 | ikea.com | works | 1.1 s | works | 1.5 s |
| 235 | telegraph.co.uk | works | 3.8 s | works | 4.1 s |
| 236 | accuweather.com | works | 4.0 s | works | 3.0 s |
| 237 | tencent.com | empty |  | blocked |  |
| 238 | loc.gov | works | 7.5 s | works | 6.6 s |
| 239 | berkeley.edu | works | 2.4 s | works | 5.9 s |
| 240 | merriam-webster.com | robot check |  | robot check |  |
| 241 | nike.com | works | 4.0 s | works | 4.2 s |
| 242 | python.org | works | 0.8 s | works | 2.3 s |
| 243 | usatoday.com | works | 1.2 s | works | 1.6 s |
| 244 | cambridge.org | robot check |  | robot check |  |
| 245 | free.fr | works | 1.7 s | second try |  |
| 246 | elpais.com | works | 1.8 s | works | 1.9 s |
| 247 | uber.com | works | 6.6 s | works | 4.5 s |
| 248 | deepl.com | second try |  | second try |  |
| 249 | redhat.com | works | 3.7 s | works | 5.4 s |
| 250 | squarespace.com | works | 1.9 s | works | 5.8 s |
| 251 | jotform.com | works | 3.1 s | works | 4.3 s |
| 252 | deepseek.com | page error |  | works | 3.5 s |
| 253 | spiegel.de | works | 1.3 s | works | 1.7 s |
| 254 | itch.io | works | 5.1 s | works | 3.0 s |
| 255 | gosuslugi.ru | unclear |  | unclear |  |
| 256 | britannica.com | robot check |  | works | 2.3 s |
| 257 | kick.com | works | 2.7 s | works | 4.3 s |
| 258 | chess.com | robot check |  | works | 1.7 s |
| 259 | lemonde.fr | works | 2.7 s | works | 3.0 s |
| 260 | surveymonkey.com | works | 3.4 s | works | 3.9 s |
| 261 | asus.com | second try |  | works | 4.4 s |
| 262 | bandcamp.com | works | 1.7 s | works | 1.6 s |
| 263 | viber.com | works | 0.9 s | works | 1.6 s |
| 264 | zoho.com | works | 2.9 s | works | 2.7 s |
| 265 | anydesk.com | robot check |  | works | 3.0 s |
| 266 | nintendo.com | works | 2.7 s | works | 4.0 s |
| 267 | wildberries.ru | unclear |  | robot check |  |
| 268 | lenovo.com | works | 4.6 s | works | 3.2 s |
| 269 | rutube.ru | works | 3.8 s | second try |  |
| 270 | craigslist.org | works | 6.3 s | second try |  |
| 271 | bild.de | works | 1.7 s | works | 2.6 s |
| 272 | mediafire.com | works | 7.7 s | works | 11.3 s |
| 273 | homedepot.com | blocked |  | blocked |  |
| 274 | prnewswire.com | works | 2.1 s | works | 3.4 s |
| 275 | airbnb.com | works | 1.5 s | works | 1.9 s |
| 276 | ivi.ru | works | 2.9 s | works | 3.8 s |
| 277 | binance.com | works | 2.2 s | works | 2.1 s |
| 278 | welt.de | works | 2.1 s | works | 3.7 s |
| 279 | nikkei.com | works | 4.5 s | works | 5.6 s |
| 280 | yelp.com | works | 2.2 s | works | 2.9 s |
| 281 | frontiersin.org | works | 1.4 s | works | 2.0 s |
| 282 | marriott.com | works | 2.6 s | works | 3.2 s |
| 283 | mckinsey.com | works | 2.6 s | works | 3.5 s |
| 284 | ssa.gov | works | 4.7 s | works | 5.6 s |
| 285 | independent.co.uk | works | 2.5 s | works | 2.9 s |
| 286 | zillow.com | works | 0.8 s | works | 2.7 s |
| 287 | kleinanzeigen.de | works | 2.7 s | works | 1.5 s |
| 288 | www.gov.br | works | 9.3 s | works | 8.3 s |
| 289 | mailchimp.com | works | 2.3 s | works | 1.8 s |
| 290 | wattpad.com | works | 2.4 s | works | 2.4 s |
| 291 | cnet.com | works | 1.7 s | works | 10.0 s |
| 292 | rakuten.com | works | 4.2 s | works | 3.5 s |
| 293 | worldbank.org | works | 1.5 s | works | 2.3 s |
| 294 | focus.de | works | 2.1 s | works | 2.4 s |
| 295 | disneyplus.com | works | 2.6 s | works | 3.8 s |
| 296 | usps.com | works | 2.0 s | works | 2.1 s |
| 297 | pexels.com | robot check |  | robot check |  |
| 298 | epa.gov | works | 3.1 s | works | 3.1 s |
| 299 | fiverr.com | works | 2.5 s | works | 3.8 s |
| 300 | imgur.com | works | 5.7 s | unclear |  |
| 301 | ameblo.jp | works | 3.2 s | works | 3.4 s |
| 302 | seznam.cz | works | 2.3 s | works | 3.5 s |
| 303 | figma.com | works | 0.5 s | works | 1.8 s |
| 304 | instructure.com | works | 2.9 s | works | 1.7 s |
| 305 | mixpanel.com | works | 2.7 s | works | 2.7 s |
| 306 | poki.com | works | 1.4 s | works | 3.4 s |
| 307 | theverge.com | works | 1.5 s | works | 2.5 s |
| 308 | deloitte.com | works | 6.7 s | works | 8.5 s |
| 309 | biblegateway.com | works | 1.4 s | works | 1.5 s |
| 310 | networkadvertising.org | works | 1.9 s | works | 4.1 s |
| 311 | huggingface.co | works | 1.8 s | works | 3.3 s |
| 312 | mercadolivre.com.br | works | 1.6 s | works | 2.0 s |
| 313 | no-ip.com | works | 2.6 s | works | 3.6 s |
| 314 | ted.com | works | 1.6 s | works | 3.0 s |
| 315 | jetbrains.com | works | 2.6 s | works | 2.4 s |
| 316 | odoo.com | works | 2.3 s | works | 3.3 s |
| 317 | corriere.it | works | 2.5 s | works | 2.3 s |
| 318 | paramountplus.com | works | 3.3 s | works | 5.9 s |
| 319 | otto.de | works | 5.3 s | works | 6.4 s |
| 320 | state.gov | works | 3.3 s | works | 4.8 s |
| 321 | repubblica.it | works | 3.0 s | works | 4.1 s |
| 322 | latimes.com | works | 1.2 s | works | 1.8 s |
| 323 | qualtrics.com | works | 2.4 s | works | 3.1 s |
| 324 | allaboutcookies.org | works | 1.8 s | works | 2.2 s |
| 325 | mercadolibre.com.ar | works | 0.9 s | works | 2.1 s |
| 326 | pikabu.ru | works | 3.1 s | works | 4.2 s |
| 327 | onet.pl | works | 4.2 s | unclear, timeout logged |  |
| 328 | pendo.io | works | 3.4 s | works | 4.1 s |
| 329 | patreon.com | second try |  | works | 3.8 s |
| 330 | pbs.org | works |  | works | 3.1 s |
| 331 | spamhaus.org | works | 1.9 s | works | 2.4 s |
| 332 | porkbun.com | works | 31.6 s | works | 4.6 s |
| 333 | jd.com | works | 3.2 s | works | 4.1 s |
| 334 | revenuecat.com | works | 7.3 s | works | 2.2 s |
| 335 | safety.google | works | 1.9 s | works | 1.6 s |
| 336 | youku.com | works | 2.6 s | works | 2.9 s |
| 337 | washington.edu | works | 14.4 s | works | 20.7 s |
| 338 | warnerbros.com | works | 1.5 s | works | 1.2 s |
| 339 | change.org | works | 2.5 s | works | 3.3 s |
| 340 | ovhcloud.com | works | 1.5 s | works | 1.5 s |
| 341 | n-tv.de | works | 2.3 s | works | 2.6 s |
| 342 | elmundo.es | works | 1.1 s | works | 2.3 s |
| 343 | costco.com | page error |  | works | 2.8 s |
| 344 | he.net | works | 1.1 s | works | 0.8 s |
| 345 | huffpost.com | works | 1.2 s | works | 1.7 s |
| 346 | myspace.com | works | 2.3 s | works | 3.4 s |
| 347 | docomo.ne.jp | works | 4.6 s | works | 4.3 s |
| 348 | nextcloud.com | works | 3.7 s | works | 4.8 s |
| 349 | datadome.co | works | 3.0 s | works | 3.7 s |
| 350 | blackberry.com | works | 1.6 s | works | 1.1 s |
| 351 | infobae.com | works | 1.8 s | works | 3.2 s |
| 352 | crazygames.com | works | 1.0 s | works | 1.8 s |
| 353 | kwai.com | works | 0.6 s | works | 0.7 s |
| 354 | whitehouse.gov | works | 1.6 s | works | 1.6 s |
| 355 | xing.com | works | 2.5 s | works | 3.3 s |
| 356 | globalsign.com | works | 3.4 s | works | 3.7 s |
| 357 | bfmtv.com | works | 2.2 s | works | 2.3 s |
| 358 | abc.es | works | 2.0 s | works | 2.0 s |
| 359 | nationalgeographic.com | works | 3.5 s | works | 5.0 s |
| 360 | youronlinechoices.com | works | 1.3 s | works | 0.9 s |
| 361 | archiveofourown.org | works | 1.0 s | works | 1.2 s |
| 362 | onesignal.com | works | 1.6 s | works | 1.8 s |
| 363 | intercom.com | works | 1.6 s | works | 2.7 s |
| 364 | netgear.com | works | 0.5 s | works | 0.7 s |
| 365 | garmin.com | works | 3.8 s | works | 1.6 s |
| 366 | twilio.com | works | 3.8 s | works | 4.3 s |
| 367 | wise.com | works | 5.1 s | works | 9.2 s |
| 368 | hostgator.com.br | works | 1.7 s | works | 1.2 s |
| 369 | statcounter.com | works | 2.2 s | works | 3.7 s |
| 370 | as.com | works | 2.2 s | works | 1.5 s |
| 371 | postgresql.org | works | 0.8 s | works | 1.1 s |
| 372 | ipinfo.io | works | 2.8 s | works | 3.1 s |
| 373 | marca.com | works | 1.6 s | works | 1.7 s |
| 374 | consultant.ru | works | 2.1 s | works | 2.6 s |
| 375 | bmw-motorrad.com.cn | works | 7.7 s | works | 6.6 s |
| 376 | amd.com | works | 3.0 s | works | 3.5 s |
| 377 | ilovepdf.com | works | 1.4 s | works | 1.5 s |
| 378 | xbox.com | works | 3.3 s | works | 5.1 s |
| 379 | olx.pl | works | 2.8 s | works | 2.7 s |
| 380 | bitdefender.net | works | 7.2 s | works | 8.4 s |
| 381 | adblockplus.org | works | 0.6 s | works | 0.8 s |
| 382 | letsencrypt.org | works | 1.2 s | works | 1.0 s |
| 383 | elespanol.com | works | 3.5 s | works | 1.8 s |
| 384 | kernel.org | works | 2.3 s | works | 1.1 s |
| 385 | iana.org | works | 0.4 s | closed |  |
| 386 | cbc.ca | works | 2.6 s | works | 3.7 s |
| 387 | finn.no | works | 2.8 s | works | 2.2 s |
| 388 | gofundme.com | works | 3.4 s | works | 2.6 s |
| 389 | lge.com | closed |  | works | 2.7 s |
| 390 | cloud.com | works | 1.8 s | works | 1.6 s |
| 391 | nlnetlabs.nl | works | 1.3 s | works | 2.2 s |
| 392 | usercentrics.eu | works | 3.0 s | works | 2.2 s |
| 393 | healthline.com | works | 1.1 s | works | 1.7 s |
| 394 | gsmarena.com | works | 0.9 s | works | 1.4 s |
| 395 | meethue.com | works | 1.1 s | works | 1.6 s |
| 396 | yale.edu | works | 1.5 s | works | 1.8 s |
| 397 | lanacion.com.ar | works | 1.9 s | works | 3.4 s |
| 398 | idnes.cz | works | 5.0 s | works | 3.0 s |
| 399 | ultimate-guitar.com | works | 0.6 s | works | 0.8 s |
| 400 | siemens.com | works | 2.3 s | works | 3.1 s |
| 401 | vivo.com | works | 2.8 s | works | 2.9 s |
| 402 | mikrotik.com | works | 1.6 s | works | 1.6 s |
| 403 | clarin.com | works | 1.7 s | works | 3.6 s |
| 404 | typeform.com | works | 2.2 s | works | 5.9 s |
| 405 | blizzard.com | works | 4.6 s | works | 2.1 s |
| 406 | jw.org | works | 19.3 s | works | 4.8 s |
| 407 | webmd.com | works | 0.9 s | second try |  |
| 408 | nypost.com | works | 4.2 s | works | 7.0 s |
| 409 | flashscore.com | works | 2.0 s | works | 5.4 s |
| 410 | xerox.com | works | 4.5 s | works | 4.7 s |
| 411 | hotpepper.jp | works | 4.2 s | works | 4.9 s |
| 412 | cookpad.com | works | 1.6 s | works | 2.9 s |
| 413 | jimdo.com | works | 2.0 s | works | 1.1 s |
| 414 | tbs.co.jp | works | 7.3 s | works | 5.9 s |
| 415 | aftonbladet.se | works | 2.5 s | works | 2.8 s |
| 416 | elconfidencial.com | works | 2.6 s | works | 3.2 s |
| 417 | dafont.com | works | 2.9 s | works | 1.2 s |
| 418 | vnexpress.net | works | 5.4 s | works | 2.3 s |
| 419 | tailscale.com | works | 1.7 s | works | 2.4 s |
| 420 | inven.co.kr | works | 24.8 s | works | 29.2 s |
| 421 | uchi.ru | works | 4.7 s | works | 2.9 s |
| 422 | vinted.fr | works | 1.4 s | works | 2.7 s |
| 423 | gismeteo.ru | works | 2.2 s | works | 2.2 s |
| 424 | indiamart.com | works | 1.2 s | works | 1.0 s |
| 425 | ubi.com | works | 3.0 s | works | 3.4 s |
| 426 | marktplaats.nl | works | 1.2 s | works | 2.3 s |
| 427 | fox.com | works | 1.0 s | works | 3.6 s |
| 428 | wiktionary.org | works | 1.5 s | works | 1.6 s |
| 429 | kakao.com | works | 7.6 s | works | 6.4 s |
| 430 | emag.ro | works | 1.1 s | works | 3.2 s |
| 431 | prom.ua | works | 0.7 s | works | 1.3 s |
| 432 | ruliweb.com | works | 3.1 s | works | 3.7 s |
| 433 | theconversation.com | works | 2.0 s | works | 2.4 s |
| 434 | wayground.com | works | 3.3 s | works | 3.4 s |
| 435 | upenn.edu | works | 1.6 s | works | 3.1 s |
| 436 | psu.edu | works | 2.3 s | works | 3.2 s |
| 437 | cnnbrasil.com.br | works | 3.0 s | works | 3.9 s |
| 438 | cricbuzz.com | works | 1.5 s | unclear |  |
| 439 | divar.ir | works | 1.6 s | works | 3.9 s |
| 440 | poste.it | works | 3.9 s | works | 2.1 s |
| 441 | fmkorea.com | works | 2.0 s | works | 3.0 s |
| 442 | irs.gov | works | 2.8 s | works | 3.8 s |
| 443 | kslawin.com | works | 0.7 s | works | 1.0 s |
| 444 | notion.com | second try, timeout logged |  | works | 7.0 s |
| 445 | larazon.es | works | 1.7 s | works | 2.3 s |
| 446 | aljazeera.com | works | 3.5 s | works | 2.1 s |
| 447 | rambler.ru | works | 1.7 s | works | 1.6 s |
| 448 | livescore.com | works | 4.5 s | works | 1.4 s |
| 449 | ixl.com | works | 2.5 s | works | 3.2 s |
| 450 | actu.fr | works | 2.0 s | works | 2.1 s |
| 451 | themoviedb.org | works | 1.7 s | works | 3.3 s |
| 452 | ilfattoquotidiano.it | works | 0.9 s | works | 1.9 s |
| 453 | uci.edu | works | 67.9 s | works | 6.5 s |
| 454 | riotgames.com | works | 2.2 s | works | 2.3 s |
| 455 | zhihu.com | works | 6.8 s | works | 4.9 s |
| 456 | stackexchange.com | works | 2.1 s | works | 4.1 s |
| 457 | suumo.jp | works | 4.7 s | works | 4.4 s |
| 458 | mundodeportivo.com | works | 1.0 s | works | 2.1 s |
| 459 | coursera.org | works | 1.2 s | works | 3.2 s |
| 460 | ampproject.org | works | 0.7 s | works | 1.3 s |
| 461 | subito.it | works | 1.1 s | works | 2.1 s |
| 462 | ilmessaggero.it | works | 0.9 s | works | 1.1 s |
| 463 | wisc.edu | works | 1.2 s | works | 1.7 s |
| 464 | litnet.com | works | 1.6 s | works | 1.4 s |
| 465 | haberler.com | works | 1.2 s | works | 2.4 s |
| 466 | funpay.com | works | 2.1 s | works | 2.4 s |
| 467 | nikkansports.com | works | 3.7 s | works | 4.3 s |
| 468 | ilmeteo.it | works | 0.6 s | works | 2.0 s |
| 469 | cardgames.io | works | 0.9 s | works | 2.0 s |
| 470 | dagbladet.no | works | 2.3 s | works | 4.5 s |
| 471 | novinky.cz | works | 1.8 s | works | 4.9 s |
| 472 | jagran.com | works | 1.2 s | works | 2.0 s |
| 473 | iltalehti.fi | works | 0.4 s | works | 0.8 s |
| 474 | protothema.gr | works | 2.5 s | works | 2.6 s |
| 475 | okdiario.com | works | 1.7 s | second try |  |
| 476 | ucla.edu | works | 1.6 s | works | 2.4 s |
| 477 | cam.ac.uk | works | 1.1 s | works | 2.0 s |
| 478 | tenki.jp | works | 4.1 s | works | 5.6 s |
| 479 | turkiye.gov.tr | works | 3.1 s | works | 5.1 s |
| 480 | fao.org | works | 1.4 s | works | 4.1 s |
| 481 | fedoraproject.org | works | 0.8 s | works | 2.0 s |
| 482 | sondakika.com | works | 1.3 s | works | 2.7 s |
| 483 | jutarnji.hr | works | 1.9 s | second try, timeout logged |  |
| 484 | eff.org | works | 7.7 s | works | 3.9 s |
| 485 | eenadu.net | works | 1.8 s | works | 1.8 s |
| 486 | sozcu.com.tr | works | 1.2 s | works | 2.9 s |
| 487 | ptt.cc | works | 1.0 s | works | 1.5 s |
| 488 | gamewith.jp | works | 3.9 s | works | 4.2 s |
| 489 | surfshark.com | works | 0.9 s | works | 2.6 s |
| 490 | myinstants.com | works | 0.8 s | works | 1.2 s |
| 491 | cardekho.com | works | 1.0 s | works | 2.7 s |
| 492 | starfall.com | works | 12.5 s | works | 4.4 s |
| 493 | zedge.net | works | 1.2 s | works | 1.9 s |
| 494 | gdz.ru | works | 0.9 s | works | 2.8 s |
| 495 | 3bmeteo.com | works | 1.2 s | works | 2.3 s |
| 496 | bt.dk | works | 1.9 s | works | 2.8 s |
| 497 | one.com | works | 1.7 s | works | 1.7 s |
| 498 | dogdrip.net | works | 2.8 s | works | 3.9 s |
| 499 | typing.com | works | 1.3 s | works | 2.8 s |
| 500 | goodreturns.in | works | 0.9 s | works | 1.5 s |
| 501 | elastic.co | works | 2.8 s | works | 3.4 s |
| 502 | kakuyomu.jp | works | 1.7 s | works | 3.8 s |
| 503 | aajtak.in | works | 1.0 s | works | 1.6 s |
| 504 | elsevier.com | works | 1.1 s | works | 2.7 s |
| 505 | va.gov | works | 4.7 s | works | 4.5 s |
| 506 | kooora.com | works | 4.9 s | works | 5.1 s |
| 507 | trilltrill.jp | works | 2.6 s | works | 2.5 s |
| 508 | pw.live | works | 3.7 s | works | 5.0 s |
| 509 | sinoptik.ua | works | 0.7 s | works | 1.1 s |
| 510 | sport24.gr | works | 1.4 s | works | 2.7 s |
| 511 | bikewale.com | works | 1.2 s | works | 1.3 s |
| 512 | sectigo.com | works | 2.2 s | works | 3.3 s |
| 513 | screener.in | works | 1.6 s | works | 2.1 s |
| 514 | autoplius.lt | works | 1.3 s | works | 1.3 s |
| 515 | jra.jp | works | 6.3 s | works | 7.4 s |
| 516 | skelbiu.lt | works | 1.1 s | works | 1.3 s |
| 517 | inleed.net | works | 4.4 s | works | 4.8 s |
| 518 | turbo.az | works | 1.5 s | works | 1.5 s |
| 519 | promiedos.com.ar | works | 2.2 s | works | 2.0 s |
| 520 | ecnavi.jp | works | 9.1 s | unclear |  |
| 521 | sarkariresult.com.cm | works | 1.1 s | works | 1.5 s |
| 522 | tjsp.jus.br | works | 4.1 s | works | 4.1 s |
| 523 | kemkes.go.id | works | 5.5 s | works | 6.4 s |
| 524 | megafon.ru | works | 2.9 s | works | 5.7 s |
| 525 | mobiledokan.com | works | 6.7 s | works | 3.1 s |
| 526 | blog.google | works | 1.0 s | works | 1.3 s |
| 527 | az24.vn | works | 1.8 s | works | 3.5 s |
| 528 | staseraintv.com | works | 0.9 s | works | 0.8 s |
| 529 | pewresearch.org | works | 2.4 s | works | 4.4 s |
| 530 | deezer.com | works | 2.4 s | works | 1.4 s |
| 531 | psychologytoday.com | works | 1.2 s | works | 2.4 s |
| 532 | overwolf.com | works | 3.1 s | works | 1.8 s |
| 533 | avira.com | works | 3.7 s | works | 3.2 s |
| 534 | pusher.com | works | 1.7 s | works | 2.1 s |
| 535 | akismet.com | works | 1.1 s | second try |  |
| 536 | synology.com | works | 1.1 s | unclear |  |
| 537 | sendbird.com | works | 0.5 s | works | 1.0 s |
| 538 | newsweek.com | works | 1.4 s | works | 2.1 s |
| 539 | sapo.pt | works | 2.7 s | works | 2.8 s |
| 540 | usgs.gov | works |  | works | 14.4 s |
| 541 | loopia.se | works | 2.0 s | works | 2.2 s |
| 542 | cmu.edu | works | 2.8 s | works | 3.2 s |
| 543 | hostinger.com | works | 2.1 s | works | 4.1 s |
| 544 | home.pl | works | 1.5 s | works | 2.4 s |
| 545 | enable-javascript.com | works | 1.1 s | works | 1.5 s |
| 546 | rapid7.com | works | 2.3 s | works | 2.4 s |
| 547 | lavanguardia.com | works | 2.2 s | works | 2.8 s |
| 548 | arstechnica.com | works | 6.4 s | works | 3.4 s |
| 549 | sciencedaily.com | works | 1.1 s | works | 1.4 s |
| 550 | rentalcars.com | works | 1.4 s | works | 2.3 s |
| 551 | ucsd.edu | empty |  | works | 7.5 s |
| 552 | crowdstrike.com | works | 2.0 s | works | 3.9 s |
| 553 | hetzner.com | works | 2.5 s | works | 3.2 s |
| 554 | utexas.edu | works | 2.1 s | works | 3.5 s |
| 555 | euronews.com | works | 2.8 s | works | 3.9 s |
| 556 | braze.eu | works | 1.3 s | works | 2.3 s |
| 557 | waze.com | works | 1.8 s | works | 2.6 s |
| 558 | mapbox.com | works | 2.8 s | works | 6.8 s |
| 559 | zdnet.com | works | 2.6 s | works | 2.5 s |
| 560 | w3schools.com | works | 0.9 s | works | 1.8 s |
| 561 | nps.gov | works | 3.6 s | works | 3.5 s |
| 562 | trello.com | works | 0.9 s | works | 2.1 s |
| 563 | bigcommerce.com | works | 1.4 s | works | 2.8 s |
| 564 | newyorker.com | works | 1.9 s | works | 4.2 s |
| 565 | git-scm.com | works | 0.5 s | works | 0.9 s |
| 566 | vice.com | works | 2.0 s | works | 3.6 s |
| 567 | yotpo.com | works | 0.7 s | works | 2.4 s |
| 568 | rbc.ru | works | 3.1 s | works | 2.3 s |
| 569 | clevelandclinic.org | works | 1.4 s | works | 2.4 s |
| 570 | ssl.com | works | 5.2 s | works | 5.0 s |
| 571 | hostpoint.ch | works | 0.6 s | works | 1.4 s |
| 572 | strava.com | works | 1.2 s | works | 2.3 s |
| 573 | ticketmaster.com | works | 3.5 s | works | 3.0 s |
| 574 | xinhuanet.com | works | 3.6 s | works | 4.3 s |
| 575 | iubenda.com | works | 1.2 s | works | 3.3 s |
| 576 | scientificamerican.com | works | 2.7 s | works | 2.7 s |
| 577 | semanticscholar.org | works | 6.1 s | works | 3.0 s |
| 578 | sky.com | works | 2.0 s | works | 3.4 s |
| 579 | meetup.com | works | 3.6 s | works | 3.3 s |
| 580 | freebsd.org | works | 1.1 s | works | 1.0 s |
| 581 | hover.com | works | 7.7 s | works | 4.2 s |
| 582 | norton.com | works | 0.8 s | works | 1.2 s |
| 583 | oreilly.com | works | 1.6 s | works | 2.6 s |
| 584 | trip.com | works | 2.1 s | works | 2.3 s |
| 585 | logitech.com | works | 1.7 s | works | 2.4 s |
| 586 | wpastra.com | works | 3.8 s | works | 6.3 s |
| 587 | pypi.org | works | 0.9 s | works | 3.3 s |
| 588 | mindbox.ru | works | 1.9 s | works | 2.9 s |
| 589 | variety.com | works | 2.0 s | works | 4.3 s |
| 590 | ionos.de | works | 2.2 s | works | 5.7 s |
| 591 | utoronto.ca | works | 1.3 s | works | 2.9 s |
| 592 | jino.ru | works | 5.8 s | works | 3.6 s |
| 593 | people.com.cn | works | 1.1 s | works | 3.2 s |
| 594 | 1password.com | works | 4.1 s | works | 9.3 s |
| 595 | island.io | works | 2.0 s | works | 8.0 s |
| 596 | donga.com | works | 9.0 s | works | 8.5 s |
| 597 | ubnt.com | works | 1.1 s | works | 2.7 s |
| 598 | datto.com | works | 1.2 s | works | 2.2 s |
| 599 | mongodb.com | empty |  | works | 5.4 s |
| 600 | census.gov | works | 2.9 s | works | 5.0 s |
| 601 | bitbucket.org | works | 1.5 s | works | 2.6 s |
| 602 | acronis.com | works | 1.5 s | works | 2.7 s |
| 603 | connatix.com | works | 3.1 s | works | 6.4 s |
| 604 | medal.tv | works | 1.5 s | works | 3.5 s |
| 605 | wunderground.com | works | 1.5 s | works | 2.4 s |
| 606 | nodejs.org | works | 0.9 s | works | 1.9 s |
| 607 | check24.de | works | 1.8 s | second try |  |
| 608 | privacymanager.io | works | 3.6 s | works | 5.0 s |
| 609 | ign.com | works | 1.4 s | works | 3.2 s |
| 610 | itu.int | works | 3.7 s | works | 3.4 s |
| 611 | proofpoint.com | works | 2.0 s | works | 2.6 s |
| 612 | fyber.com | works | 1.1 s | works | 2.9 s |
| 613 | tvsquared.com | works | 0.6 s | works | 2.4 s |
| 614 | ycombinator.com | works | 2.5 s | works | 4.4 s |
| 615 | truste.com | works | 1.1 s | works | 3.4 s |
| 616 | nba.com | works | 3.8 s | works | 5.1 s |
| 617 | gmx.net | works | 1.8 s | works | 2.0 s |
| 618 | sap.com | works | 4.3 s | works | 4.7 s |
| 619 | asu.edu | works | 2.3 s | works | 3.1 s |
| 620 | adthrive.com | works | 1.4 s | works | 4.6 s |
| 621 | marksandspencer.com | works | 5.5 s | works | 1.9 s |
| 622 | verisoul.ai | works | 1.3 s | works | 1.9 s |
| 623 | justice.gov | works | 2.4 s | works | 2.5 s |
| 624 | house.gov | works | 3.7 s | works | 2.0 s |
| 625 | ufl.edu | works | 3.1 s | works | 3.6 s |
| 626 | web.dev | works | 1.8 s | works | 3.5 s |
| 627 | unicef.org | works | 0.9 s | works | 3.0 s |
| 628 | bazaarvoice.com | works | 1.1 s | works | 2.2 s |
| 629 | useinsider.com | works | 2.8 s | works | 4.0 s |
| 630 | expressen.se | works | 1.3 s | works | 2.6 s |
| 631 | ahrefs.com | works | 1.9 s | works | 3.4 s |
| 632 | strato.de | works | 1.2 s | works | 2.0 s |
| 633 | quantummetric.com | works | 6.4 s | works | 11.2 s |
| 634 | kandji.io | works | 1.4 s | works | 3.1 s |
| 635 | verizon.com | works | 3.1 s | works | 1.8 s |
| 636 | mpg.de | works | 2.4 s | works | 3.3 s |
| 637 | techtarget.com | works | 2.2 s | works | 2.5 s |
| 638 | cursor.com | works | 2.2 s | works | 2.0 s |
| 639 | cnil.fr | works | 1.2 s | works | 2.5 s |
| 640 | truecaller.com | works | 1.2 s | works | 2.1 s |
| 641 | wikisource.org | works | 0.9 s | works | 1.2 s |
| 642 | engadget.com | works | 1.1 s | works | 1.8 s |
| 643 | wpengine.com | works | 2.8 s | works | 4.5 s |
| 644 | sinsay.com | works | 2.2 s | works | 3.5 s |
| 645 | locaweb.com.br | froze, timeout logged |  | works | 3.6 s |
| 646 | elegantthemes.com | works | 1.7 s | works | 1.8 s |
| 647 | asana.com | works | 1.7 s | works | 3.1 s |
| 648 | meituan.com | works | 2.5 s | works | 2.7 s |
| 649 | wikihow.com | works | 0.6 s | works | 1.7 s |
| 650 | split.io | works | 1.0 s | works | 1.1 s |
| 651 | abcnews.com | works | 3.4 s | works | 7.2 s |
| 652 | icann.org | works | 1.6 s | works | 2.7 s |
| 653 | getbootstrap.com | works | 4.4 s | works | 1.3 s |
| 654 | matterport.com | works | 1.1 s | works | 2.0 s |
| 655 | hbomax.com | works | 0.9 s | works | 1.9 s |
| 656 | rustdesk.com | works | 0.9 s | works | 3.7 s |
| 657 | messenger.com | works | 1.5 s | works | 1.9 s |
| 658 | signal.org | works | 1.0 s | works | 1.5 s |
| 659 | purdue.edu | works | 2.0 s | works | 2.9 s |
| 660 | nyu.edu | works | 2.2 s | works | 2.7 s |
| 661 | shodan.io | works | 0.6 s | works | 1.0 s |
| 662 | samba.tv | works | 0.6 s | works | 0.9 s |
| 663 | tawk.to | works | 1.5 s | unclear |  |
| 664 | barnesandnoble.com | works | 2.8 s | works | 4.0 s |
| 665 | semrush.com | works | 1.8 s | works | 5.5 s |
| 666 | kde.org | works | 1.0 s | works | 1.3 s |
| 667 | ny.gov | works | 1.3 s | works | 2.0 s |
| 668 | terra.com.br | works | 5.7 s | works | 4.0 s |
| 669 | mashable.com | works | 1.0 s | works | 1.9 s |
| 670 | gallup.com | works | 2.5 s | works | 3.0 s |
| 671 | bunny.net | works | 1.2 s | works | 2.0 s |
| 672 | ringcentral.com | works | 3.4 s | works | 3.7 s |
| 673 | egnyte.com | works | 4.9 s | works | 6.3 s |
| 674 | themeisle.com | works | 1.3 s | works | 1.4 s |
| 675 | verkada.com | works | 1.1 s | works | 1.9 s |
| 676 | smythstoys.com | blocked |  | blocked |  |
| 677 | ubc.ca | works | 1.1 s | works | 2.3 s |
| 678 | mirror.co.uk | works | 3.2 s | unclear |  |
| 679 | energy.gov | works | 3.7 s | unclear |  |
| 680 | weatherbug.net | works | 1.0 s | works | 1.6 s |
| 681 | nielsen.com | works | 4.2 s | works | 2.6 s |
| 682 | jumpcloud.com | works | 1.5 s | works | 1.9 s |
| 683 | grafana.com | works | 1.5 s | works | 2.6 s |
| 684 | altervista.org | works | 1.2 s | works | 1.6 s |
| 685 | bytedance.com | works | 2.1 s | works | 1.9 s |
| 686 | ucdavis.edu | works | 1.9 s | works | 3.2 s |
| 687 | vanityfair.it | works | 1.1 s | works | 2.9 s |
| 688 | aboutcookies.org | works | 0.6 s | works | 0.9 s |
| 689 | illinois.edu | works | 3.4 s | works | 4.2 s |
| 690 | snapkit.com | works | 1.9 s | works | 1.9 s |
| 691 | splashtop.com | works | 1.3 s | works | 1.7 s |
| 692 | cookiebot.com | works | 4.1 s | works | 2.4 s |
| 693 | cctv.com | works | 3.4 s | works | 3.9 s |
| 694 | medicalnewstoday.com | works | 1.0 s | works | 1.6 s |
| 695 | ey.com | works | 5.7 s | works | 6.0 s |
| 696 | ethz.ch | works | 1.1 s | works | 1.2 s |
| 697 | beget.com | works | 3.1 s | works | 3.0 s |
| 698 | beeline.ru | works | 2.8 s | works | 4.4 s |
| 699 | unc.edu | works | 3.6 s | works | 6.2 s |
| 700 | umd.edu | unclear |  | works | 37.7 s |
| 701 | home-assistant.io | works | 0.8 s | works | 5.1 s |
| 702 | nova.rs | works | 1.2 s | works | 2.1 s |
| 703 | geotrust.com | works | 2.0 s | works | 2.2 s |
| 704 | threatlocker.com | works | 9.7 s | works | 3.7 s |
| 705 | techradar.com | works | 3.2 s | unclear |  |
| 706 | collegeboard.org | works | 9.7 s | works | 5.4 s |
| 707 | garena.com | works |  | works | 5.7 s |
| 708 | hihonor.com | works | 1.6 s | works | 7.0 s |
| 709 | humoruniv.com | works | 4.4 s | works | 4.8 s |
| 710 | sacnilk.com | works | 1.3 s | works | 2.0 s |
| 711 | usc.edu | works | 2.9 s | works | 2.5 s |
| 712 | moodle.com | works | 0.7 s | works | 1.0 s |
| 713 | gdz-raketa.ru | works | 3.3 s | works | 2.7 s |
| 714 | vu.edu.pk | works | 27.8 s | works | 19.9 s |
| 715 | schneevonmorgen.com | works | 1.1 s | works | 1.5 s |
| 716 | bkn.go.id | works | 9.8 s | works | 6.1 s |
| 717 | opensource.org | works | 2.5 s | works | 3.7 s |
| 718 | trustindex.io | works | 1.3 s | works | 2.4 s |
| 719 | lokalise.com | works | 1.4 s | works | 1.8 s |
| 720 | abril.com.br | works | 0.5 s | works | 1.0 s |
| 721 | gameanalytics.com | works | 0.8 s | works | 1.9 s |
| 722 | vox.com | works | 1.8 s | works | 3.0 s |
| 723 | mlb.com | works | 4.9 s | works | 5.1 s |
| 724 | faa.gov | works | 1.4 s | works | 2.4 s |
| 725 | hamyar.me | works | 2.3 s | works | 1.6 s |
| 726 | laravel.com | works | 1.6 s | works | 3.0 s |
| 727 | starmakerstudios.com | works | 5.5 s | works | 2.9 s |
| 728 | gutenberg.org | works | 0.8 s | works | 0.9 s |
| 729 | sweb.ru | works | 5.4 s | works | 9.3 s |
| 730 | zalo.me | works | 5.4 s | works | 5.8 s |
| 731 | goguardian.com | works | 4.1 s | works | 5.1 s |
| 732 | arizona.edu | works | 1.4 s | works | 3.0 s |
| 733 | miro.com | works | 1.2 s | works | 2.5 s |
| 734 | java.com | works | 2.2 s | works | 3.2 s |
| 735 | samsungknox.com | works | 1.0 s | works | 2.0 s |
| 736 | sonos.com | works | 1.6 s | works | 2.3 s |
| 737 | last.fm | works | 1.4 s | works | 2.0 s |
| 738 | ifeng.com | works | 2.7 s | works | 4.3 s |
| 739 | heise.de | works | 2.4 s | works | 3.2 s |
| 740 | scmp.com | works | 1.0 s | works | 1.5 s |
| 741 | urbanairship.com | works | 1.0 s | works | 2.0 s |
| 742 | fotmob.com | works | 3.0 s | works | 2.4 s |
| 743 | sfr.fr | works | 1.3 s | works | 1.5 s |
| 744 | istockphoto.com | works | 1.6 s | works | 1.9 s |
| 745 | livechatinc.com | works | 1.6 s | works | 2.9 s |
| 746 | canonical.com | works | 2.3 s | works | 2.4 s |
| 747 | rollingstone.com | works | 1.3 s | works | 1.5 s |
| 748 | proton.me | works | 2.3 s | works | 1.8 s |
| 749 | customer.io | works | 1.2 s | works | 2.8 s |
| 750 | siriusxm.com | empty |  | empty |  |
| 751 | slate.com | works | 1.1 s | works | 1.7 s |
| 752 | generatepress.com | works | 2.0 s | works | 1.7 s |
| 753 | instacart.com | works | 2.0 s | works | 1.8 s |
| 754 | ccc.de | works | 1.2 s | works | 1.9 s |
| 755 | chinadaily.com.cn | works | 2.0 s | works | 3.0 s |
| 756 | audible.com | works | 7.1 s | unclear |  |
| 757 | tenable.com | works | 2.6 s | works | 5.0 s |
| 758 | ynet.co.il | works | 2.9 s | works | 5.4 s |
| 759 | guard.io | works | 1.4 s | works | 2.7 s |
| 760 | colorado.edu | works | 1.7 s | works | 2.7 s |
| 761 | bigcartel.com | works | 1.0 s | works | 1.5 s |
| 762 | zscaler.com | works | 1.8 s | works | 4.0 s |
| 763 | matomo.org | works | 8.2 s | works | 2.2 s |
| 764 | technologyreview.com | works | 1.1 s | works | 2.0 s |
| 765 | duosecurity.com | works | 2.6 s | works | 2.8 s |
| 766 | correoargentino.com.ar | works | 4.4 s | works | 5.5 s |
| 767 | eurodns.com | works | 1.2 s | works | 1.9 s |
| 768 | dhs.gov | works | 2.1 s | works | 3.1 s |
| 769 | express.co.uk | works | 1.5 s | works | 1.2 s |
| 770 | perl.org | works | 2.0 s | works | 1.9 s |
| 771 | excite.co.jp | works | 1.6 s | works | 3.3 s |
| 772 | medlineplus.gov | works | 1.7 s | works | 1.5 s |
| 773 | thomsonreuters.com | works | 10.5 s | unclear |  |
| 774 | accenture.com | works | 5.2 s | unclear |  |
| 775 | made-in-china.com | works | 0.7 s | works | 1.2 s |
| 776 | judge.me | works | 1.8 s | works | 1.2 s |
| 777 | nbcuni.com | works | 1.6 s | works | 4.2 s |
| 778 | digg.com | works | 4.6 s | works | 4.6 s |
| 779 | hollywoodreporter.com | works | 3.2 s | unclear |  |
| 780 | iheart.com | works | 1.4 s | works | 1.7 s |
| 781 | owasp.org | works | 0.9 s | works | 1.1 s |
| 782 | archives.gov | works | 2.5 s | works | 6.4 s |
| 783 | parallels.com | works | 1.4 s | works | 1.9 s |
| 784 | texas.gov | works | 2.1 s | works | 2.2 s |
| 785 | iea.org | works | 1.3 s | works | 2.4 s |
| 786 | ibb.co | works | 1.2 s | works | 1.1 s |
| 787 | lww.com | works | 1.1 s | works | 2.1 s |
| 788 | minecraft.net | works | 2.6 s | works | 2.4 s |
| 789 | airtable.com | works | 2.2 s | works | 4.1 s |
| 790 | archlinux.org | works | 0.6 s | works | 0.8 s |
| 791 | webflow.com | works | 3.0 s | works | 3.8 s |
| 792 | ladepeche.fr | works | 3.5 s | works | 2.9 s |
| 793 | sakura.ne.jp | works | 5.2 s | works | 6.5 s |
| 794 | powerbi.com | works | 4.4 s | works | 6.7 s |
| 796 | simplisafe.com | works | 6.3 s | unclear |  |
| 797 | brightspace.com | works | 5.1 s | works | 2.8 s |
| 798 | suno.com | unclear |  | works | 2.1 s |
| 799 | ilo.org | works | 0.8 s | works | 1.2 s |
| 800 | malwarebytes.com | works | 1.8 s | works | 2.4 s |
| 801 | smh.com.au | works | 1.2 s | works | 1.7 s |
| 802 | rudderstack.com | works | 1.2 s | works | 2.1 s |
| 803 | mixcloud.com | works | 1.5 s | works | 1.9 s |
| 805 | redis.io | works | 1.3 s | works | 2.8 s |
| 806 | dondominio.com | works | 1.9 s | works | 2.5 s |
| 807 | websupport.sk | works | 0.9 s | works | 2.1 s |
| 808 | weplayapp.com | works | 1.6 s | works | 1.7 s |
| 809 | disney.com | works | 2.7 s | works | 5.3 s |
| 810 | vercel.com | works | 2.1 s | works | 2.6 s |
| 811 | ria.ru | works | 2.5 s | works | 3.9 s |
| 812 | nsw.gov.au | works | 1.4 s | works | 2.7 s |
| 813 | here.com | works | 2.2 s | works | 3.6 s |
| 814 | evernote.com | page error |  | works | 2.5 s |
| 815 | harman.com | works | 4.1 s | works | 4.9 s |
| 816 | daum.net | works | 3.3 s | works | 4.5 s |
| 817 | northwestern.edu | works | 6.5 s | works | 5.8 s |
| 818 | worldcat.org | works | 1.4 s | works | 2.0 s |
| 819 | rspamd.com | works | 1.4 s | works | 2.1 s |
| 820 | sueddeutsche.de | works | 1.3 s | works | 2.4 s |
| 821 | brevo.com | works | 3.8 s | works | 3.4 s |
| 822 | ouraring.com | works | 1.7 s | works | 1.9 s |
| 823 | apachefriends.org | works | 1.2 s | works | 1.3 s |
| 824 | adguard.com | works | 2.7 s | works | 3.6 s |
| 825 | sportradar.com | works | 0.7 s | works | 1.2 s |
| 826 | newsbreak.com | works | 1.8 s | works | 2.0 s |
| 827 | rajasthan.gov.in | works | 2.3 s | works | 5.9 s |
| 828 | philips.com | works | 1.5 s | works | 3.2 s |
| 829 | kpmg.com | works | 1.2 s | works | 2.6 s |
| 830 | woocommerce.com | works | 1.3 s | works | 3.7 s |
| 831 | ti.com | empty |  | empty |  |
| 832 | global-e.com | works | 4.6 s | works | 1.9 s |
| 833 | entrepreneur.com | works | 1.7 s | works | 3.0 s |
| 834 | accor.com | works | 1.8 s | works | 2.1 s |
| 835 | zapier.com | works | 1.4 s | works | 1.4 s |
| 836 | gesetze-im-internet.de | works | 0.7 s | works | 0.7 s |
| 837 | hindustantimes.com | works | 1.0 s | works | 1.4 s |
| 838 | wshareit.com | works | 0.4 s | works | 1.8 s |
| 839 | ors.at | works | 3.4 s | works | 2.6 s |
| 840 | wa.gov | works | 3.6 s | works | 5.3 s |
| 841 | loom.com | works | 2.7 s | works | 3.1 s |
| 842 | faz.net | works | 1.7 s | works | 1.4 s |
| 843 | chip.de | works | 5.8 s | works | 2.0 s |
| 844 | transip.nl | works | 1.4 s | works | 2.6 s |
| 845 | incognia.com | works | 1.9 s | works | 4.2 s |
| 846 | news.cn | works | 4.4 s | works | 4.9 s |
| 847 | livescience.com | works | 1.9 s | works | 3.9 s |
| 848 | gitbook.io | works | 1.8 s | works | 1.7 s |
| 849 | ucoz.ru | works | 1.7 s | works | 2.8 s |
| 850 | cookieyes.com | works | 0.2 s | works | 1.4 s |
| 851 | tamu.edu | works | 2.8 s | works | 3.7 s |
| 852 | zynga.com | works | 5.1 s | works | 2.2 s |
| 853 | indianexpress.com | works | 1.4 s | works | 2.4 s |
| 854 | treasury.gov | works | 1.8 s | works | 2.7 s |
| 855 | nextdns.io | works | 0.9 s | works | 1.5 s |
| 856 | centos.org | works | 1.3 s | works | 1.7 s |
| 857 | cisa.gov | works | 1.2 s | works | 2.2 s |
| 858 | immersivelabs.com | works | 1.7 s | works | 2.7 s |
| 859 | meitu.com | works | 34.5 s | works | 2.6 s |
| 860 | 1c.ru | works | 2.0 s | works | 2.6 s |
| 861 | shazam.com | works | 1.1 s | works | 2.8 s |
| 862 | clickup.com | works | 1.7 s | works | 4.0 s |
| 863 | curl.se | works | 8.2 s | works | 0.5 s |
| 864 | tsinghua.edu.cn | works | 4.5 s | works | 4.1 s |
| 865 | theglobeandmail.com | works | 3.3 s | second try, timeout logged |  |
| 866 | wandera.com | page error |  | works | 5.3 s |
| 867 | wayfair.com | works | 1.8 s | works | 3.1 s |
| 868 | sjtu.edu.cn | works | 9.0 s | works | 7.6 s |
| 869 | zend.com | works | 1.8 s | works | 2.1 s |
| 870 | crealitycloud.com | works | 1.9 s | works | 2.0 s |
| 871 | sfgate.com | works | 3.4 s | works | 3.8 s |
| 872 | unisoc.com | works | 8.4 s | works | 5.6 s |
| 873 | osu.edu | works | 1.4 s | works | 4.2 s |
| 874 | uspto.gov | works | 1.5 s | works | 2.3 s |
| 875 | livehindustan.com | works | 1.3 s | works | 3.4 s |
| 876 | thetimes.co.uk | works | 2.7 s | works | 4.0 s |
| 877 | ipapi.co | works | 4.4 s | works | 1.2 s |
| 878 | mountain.com | works | 5.2 s | works | 9.0 s |
| 879 | freshdesk.com | works | 1.6 s | works | 3.9 s |
| 880 | eastmoney.com | works | 0.8 s | works | 1.3 s |
| 881 | ncsu.edu | works | 1.7 s | works | 2.6 s |
| 882 | irishtimes.com | works | 1.7 s | works | 6.4 s |
| 883 | ctvnews.ca | works | 1.1 s | works | 3.1 s |
| 884 | testbook.com | works | 4.6 s | works | 2.1 s |
| 885 | elevenlabs.io | works | 0.6 s | works | 2.7 s |
| 886 | cutt.ly | works | 0.9 s | works | 1.5 s |
| 887 | gumroad.com | works | 0.7 s | works | 1.4 s |
| 888 | granbluefantasy.jp | works | 4.6 s | works | 8.2 s |
| 889 | webs.com | works | 2.2 s | works | 3.9 s |
| 890 | ifconfig.me | works | 2.0 s | works | 1.3 s |
| 891 | spot.im | works | 1.6 s | works | 4.1 s |
| 892 | rutgers.edu | works | 9.1 s | works | 5.4 s |
| 893 | heart.org | robot check |  | robot check |  |
| 894 | unisys.com | works | 2.7 s | works | 4.7 s |
| 895 | dhl.de | works | 2.4 s | works | 1.7 s |
| 896 | rokt.com | works | 1.9 s | works | 3.7 s |
| 897 | watchguard.com | works | 1.5 s | works | 2.3 s |
| 898 | dnsimple.com | works | 2.4 s | works | 2.2 s |
| 899 | legislation.gov.uk | works | 1.2 s | works | 1.4 s |
| 900 | osym.gov.tr | works | 2.6 s | works | 1.3 s |
| 901 | tagesschau.de | works | 1.4 s | works | 1.6 s |
| 902 | sprinklr.com | works | 2.3 s | works | 3.0 s |
| 903 | freedesktop.org | works | 0.6 s | works | 1.3 s |
| 904 | ucsb.edu | works | 1.7 s | works | 3.5 s |
| 905 | carnet.hr | works | 1.2 s | works | 1.9 s |
| 906 | haxx.se | works | 0.4 s | works | 0.6 s |
| 907 | crazyegg.com | works | 1.3 s | works | 1.3 s |
| 908 | fortinet.com | works | 3.9 s | works | 4.9 s |
| 909 | calameo.com | works |  | works | 2.2 s |
| 910 | tomshardware.com | works | 2.8 s | works | 5.7 s |
| 911 | caniuse.com | works | 6.1 s | works | 3.2 s |
| 912 | ip.sb | works | 1.2 s | works | 2.0 s |
| 913 | bazos.sk | works | 0.5 s | works | 1.0 s |
| 914 | vietjack.com | works | 6.4 s | works | 4.2 s |
| 915 | senderscore.com | works | 2.3 s | works | 5.4 s |
| 916 | thehindu.com | works | 0.9 s | works | 1.5 s |
| 917 | opencode.ai | works | 0.9 s | works | 2.4 s |
| 918 | rottentomatoes.com | works | 12.0 s | works | 3.4 s |
| 919 | cpan.org | works | 7.9 s | works | 1.2 s |
| 920 | podbean.com | works | 2.2 s | works | 2.6 s |
| 921 | ntp.br | works | 2.5 s | works | 2.4 s |
| 922 | tupi.fm | works | 1.3 s | works | 2.9 s |
| 923 | usa.gov | works | 1.8 s | works | 3.6 s |
| 924 | cloudflarestatus.com | works | 0.8 s | works | 1.0 s |
| 925 | userway.org | works | 1.6 s | works | 1.1 s |
| 926 | ntppool.org | works | 0.6 s | works | 2.9 s |
| 927 | aepd.es | works | 1.1 s | works | 1.6 s |
| 928 | meteored.com.ar | works | 0.5 s | works | 0.7 s |
| 929 | docusign.com | empty |  | empty |  |
| 930 | cvent.com | works | 2.2 s | works | 4.1 s |
| 931 | wikibooks.org | works | 0.6 s | works | 1.5 s |
| 932 | nyc.gov | works | 1.9 s | works | 2.0 s |
| 933 | vt.edu | works | 2.8 s | works | 4.1 s |
| 934 | esa.int | works | 1.1 s | works | 1.9 s |
| 935 | test-uz.ru | works | 1.1 s | works | 1.4 s |
| 936 | imagemagick.org | works | 1.4 s | works | 2.3 s |
| 937 | crunchbase.com | works | 0.6 s | works | 1.2 s |
| 938 | history.com | works | 2.1 s | works | 2.3 s |
| 939 | citrix.com | works | 1.7 s | works | 2.8 s |
| 940 | libero.it | works | 1.6 s | works | 2.0 s |
| 941 | cancer.gov | works | 1.1 s | works | 1.7 s |
| 942 | nokia.com | works | 1.0 s | works | 1.4 s |
| 943 | bu.edu | works | 3.7 s | works | 8.0 s |
| 944 | ed.ac.uk | works | 1.9 s | works | 1.3 s |
| 945 | fool.com | works | 1.6 s | works | 2.1 s |
| 946 | ihc.ru | works | 2.0 s | works | 2.6 s |
| 947 | nbc.com | works | 2.3 s | works | 4.7 s |
| 948 | the-ozone-project.com | works | 1.5 s | works | 2.5 s |
| 949 | univie.ac.at | works | 2.7 s | works | 5.7 s |
| 950 | nfl.com | works | 2.2 s | works | 3.0 s |
| 951 | mobilityware.com | works | 2.0 s | works | 2.4 s |
| 952 | vigo.tech | works | 2.1 s | works | 2.7 s |
| 953 | mirtesen.ru | works | 2.3 s | works | 3.2 s |
| 954 | domaindetails.com | works | 1.6 s | closed |  |
| 955 | videolan.org | works | 1.1 s | works | 3.7 s |
| 956 | walkme.com | works | 1.6 s | works | 4.7 s |
| 957 | monday.com | works | 2.8 s | works | 4.6 s |
| 958 | libsyn.com | works | 11.0 s | works | 16.7 s |
| 959 | yeastar.com | works | 4.8 s | works | 6.4 s |
| 960 | mihanwebhost.com | works | 2.2 s | works | 3.3 s |
| 961 | e-recht24.de | works | 2.0 s | works | 2.0 s |
| 962 | eyeota.net | works | 2.3 s | works | 2.7 s |
| 963 | heyzine.com | works | 1.2 s | works | 2.4 s |
| 964 | int08h.com | works | 0.7 s | works | 1.9 s |
| 965 | openldap.org | works | 1.0 s | works | 1.1 s |
| 966 | tmz.com | works | 2.2 s | works | 1.9 s |
| 967 | franceinfo.fr | works | 1.6 s | works | 1.0 s |
| 968 | nobelprize.org | works | 1.0 s | works | 5.2 s |
| 969 | rtve.es | works | 4.4 s | works | 14.2 s |
| 970 | walgreens.com | works | 3.7 s | works | 3.8 s |
| 971 | twingate.com | works | 1.0 s | works | 1.8 s |
| 972 | backblaze.com | works | 2.0 s | works | 2.3 s |
| 973 | fullstory.com | works | 1.5 s | works | 1.9 s |
| 974 | ardmediathek.de | works | 1.8 s | works | 1.4 s |
| 975 | liveintent.com | works | 0.6 s | works | 1.0 s |
| 976 | caltech.edu | works | 1.3 s | works | 1.6 s |
| 977 | centurygame.com | works | 35.0 s | works | 5.0 s |
| 978 | tradingeconomics.com | works | 1.5 s | works | 2.5 s |
| 979 | medscape.com | works | 1.4 s | works | 1.5 s |
| 980 | revcontent.com | works | 1.6 s | works | 1.8 s |
| 981 | wdr.de | works | 1.7 s | works | 1.7 s |
| 982 | 257.cz | works | 1.8 s | works | 1.7 s |
| 983 | adyen.com | works | 5.0 s | works | 3.0 s |
| 984 | aarp.org | works | 3.1 s | works | 5.0 s |
| 985 | codeberg.org | dialog, timeout logged |  | dialog, timeout logged |  |
| 986 | joyn.de | works | 1.7 s | works | 2.2 s |
| 987 | drmgms.com | works | 0.9 s | works | 1.3 s |
| 988 | parsely.com | works | 1.3 s | works | 2.1 s |
| 989 | lenta.ru | works | 2.7 s | works | 2.6 s |
| 990 | brightcove.com | works | 5.9 s | works | 5.1 s |
| 991 | sfu.ca | works | 3.1 s | works | 4.3 s |
| 992 | cygwin.com | works | 1.2 s | works | 1.3 s |
| 993 | pitt.edu | works | 2.5 s | works | 5.9 s |
| 994 | jampp.com | works | 1.8 s | works | 2.0 s |
| 995 | postman.com | works | 2.1 s | works | 3.5 s |
| 996 | pccc.com | works | 3.2 s | works | 3.1 s |
| 997 | pastebin.com | works | 0.9 s | works | 1.1 s |
| 998 | tagesspiegel.de | works | 1.3 s | works | 1.7 s |
| 999 | theregister.com | works | 2.0 s | works | 2.3 s |
| 1000 | dish.com | works | 4.4 s | second try, timeout logged |  |

2 sites tested on both phones are counted but omitted here.
