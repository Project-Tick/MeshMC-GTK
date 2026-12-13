itstool = find_program('itstool', native: true, required: get_option('help'))
help_enabled = itstool.found()

if help_enabled
  gnome.yelp(app_id, sources: ['index.page'])
endif

summary('User guide', help_enabled, bool_yn: true)
